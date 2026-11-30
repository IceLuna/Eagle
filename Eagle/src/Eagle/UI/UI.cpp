#include "egpch.h"

#include "UI.h"
#include "Eagle/Classes/Font.h"

#include "Eagle/Audio/SoundGroup.h"
#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Utils/PlatformUtils.h"
#include "Eagle/Components/Components.h"
#include "Eagle/Audio/AudioEngine.h"
#include "Eagle/Core/Project.h"
#include "Eagle/Renderer/TextureCompressor.h"

#include "Platform/Vulkan/VulkanImage.h"
#include "Platform/Vulkan/VulkanTexture2D.h"
#include "Platform/Vulkan/VulkanUtils.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_vulkan.h>
#include <ImGuizmo.h>

namespace Eagle::UI
{
	struct FontData
	{
		ImFont* Font = nullptr;
		float BaseSize = 17.0f;

		void Init(const Path& path, float dpi)
		{
			ImGuiIO& io = ImGui::GetIO();

			ImFontConfig config = {};
			config.OversampleH = 2;
			config.OversampleV = 1;
			config.PixelSnapH = true;

			const ImWchar* ranges = io.Fonts->GetGlyphRangesCyrillic();
			const float fontSize = BaseSize * dpi;
			Font = io.Fonts->AddFontFromFileTTF(Utils::AsString(path).c_str(), fontSize, &config, ranges);
		}
	};

	struct FontContext
	{
		constexpr static uint32_t NumFonts = 4;

		union
		{
			struct
			{
				// When changed , update `NumFonts`
				FontData Regular;
				FontData Bold;
				FontData Header;
				FontData Header2;
			};

			FontData Fonts[NumFonts];
		};

		FontContext()
		    : Regular{ nullptr, 17.0f }
		    , Bold{ nullptr, 17.0f }
		    , Header{ nullptr, 24.0f }
		    , Header2{ nullptr, 32.0f }
		{}
	};

	static constexpr int s_IDBufferSize = 32;
	static uint64_t s_ID = 0;
	static char s_IDBuffer[s_IDBufferSize];
	static const VkImageLayout s_VulkanImageLayout = ImageLayoutToVulkan(ImageReadAccess::PixelShaderRead);
	static const char* s_HelpMarker = "(?)";
	static FontContext s_Fonts;
	static const char* s_FloatFormat = "%.4f";
	static std::vector<float> s_PropertyMaxValueWidths;
	static OpenAssetCallback s_OpenAssetCallback;

	namespace
	{
		// Returns the width of a tree node's collapser arrow.
		// Used to move a tree to the left so that children names are all aligned vertically
		float GetTreeNodeArrowOffset(ImGuiTreeNodeFlags treeFlags)
		{
			ImGuiContext& g = *GImGui;
			const ImGuiStyle& style = g.Style;
			const bool display_frame = (treeFlags & ImGuiTreeNodeFlags_Framed) != 0;
			ImGuiWindow* window = ImGui::GetCurrentWindow();
			const ImVec2 padding = (display_frame || (treeFlags & ImGuiTreeNodeFlags_FramePadding)) ? style.FramePadding : ImVec2(style.FramePadding.x, ImMin(window->DC.CurrLineTextBaseOffset, style.FramePadding.y));
			return g.FontSize + (display_frame ? padding.x * 3 : padding.x * 2);
		}

		// "Namespace.Outer+MyStruct" -> "MyStruct"
		std::string_view GetShortTypeName(std::string_view typeName)
		{
			const size_t pos = typeName.find_last_of(".+/");
			return pos == std::string_view::npos ? typeName : typeName.substr(pos + 1);
		}

		// ID of a tree node of a `Struct` field. Array elements' open states are looked up by it when elements are reordered
		constexpr const char* s_StructTreeNodeID = "##StructTreeNode";

		float GetArrayElementDragHandleWidth()
		{
			return ImGui::GetFontSize() * 0.6f;
		}

		// Draws a "six dots" grip that can be dragged to reorder array elements. Should be called after the element is drawn.
		// It doesn't take part in the layout: the element's label reserves space for it (see `GetArrayElementDragHandleWidth()`).
		// If it was placed before the label as a regular item, the label would no longer be the first item on its line,
		// so the label's vertical offset (labels are moved down to line up with framed widgets) would only apply to the label's text,
		// while the items that follow it on the same line (help marker, `Remove` button) would stay at the line's original Y.
		// @payloadType. Must be unique per array, so that elements can't be dropped into another array
		// @rect. Screen space rectangle of the handle. Its height should match the element's first line
		void DrawArrayElementDragHandle(const char* payloadType, size_t idx, const ImRect& rect)
		{
			const ImGuiID id = ImGui::GetID("##ReorderHandle");
			if (!ImGui::ItemAdd(rect, id))
				return;

			bool bHovered = false, bHeld = false;
			ImGui::ButtonBehavior(rect, id, &bHovered, &bHeld);
			const bool bActive = ImGui::IsItemActive();
			const bool bHighlighted = bActive || ImGui::IsItemHovered();
			if (bHighlighted)
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			if (!bActive)
				ImGui::SetItemTooltip("Drag to reorder");

			// Grip: 2 columns x 3 rows of dots
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			const ImU32 color = ImGui::GetColorU32(bHighlighted ? ImGuiCol_Text : ImGuiCol_TextDisabled);
			const float radius = ImMax(1.f, ImGui::GetFontSize() * 0.08f);
			const float offsetX = radius * 1.75f;
			const float offsetY = radius * 3.f;
			const ImVec2 center = rect.GetCenter();
			for (int row = -1; row <= 1; ++row)
			{
				drawList->AddCircleFilled(ImVec2(center.x - offsetX, center.y + row * offsetY), radius, color, 6);
				drawList->AddCircleFilled(ImVec2(center.x + offsetX, center.y + row * offsetY), radius, color, 6);
			}

			if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoHoldToOpenOthers))
			{
				ImGui::SetDragDropPayload(payloadType, &idx, sizeof(idx));
				ImGui::Text("[%zu]", idx);
				ImGui::EndDragDropSource();
			}
		}

		// Makes an array element row a drop target for elements dragged via `DrawArrayElementDragHandle`.
		// Should be called right after the element is drawn (when the cursor is at the start of the next row).
		// Dropping onto the upper half of the element inserts the dragged element before it, onto the lower half - after it.
		// A line is drawn where the element will be inserted.
		// @rowStart. Cursor screen position before the element was drawn
		// @bSplitByFirstLine. If true, only the first line is split in halves and anything below it is considered as the lower half.
		//                     Used for expandable elements (structs) so that an expanded element behaves the same as a collapsed one
		// Returns true if an element was dropped and needs to be moved. `outFrom` - its current index, `outTo` - its new index
		bool ArrayElementDropTarget(const char* payloadType, size_t idx, ImVec2 rowStart, bool bSplitByFirstLine, size_t& outFrom, size_t& outTo)
		{
			if (!ImGui::GetDragDropPayload())
				return false; // Nothing is being dragged

			ImGuiWindow* window = ImGui::GetCurrentWindow();
			const float halfSpacingY = ImGui::GetStyle().ItemSpacing.y * 0.5f;
			const float rowEndY = ImGui::GetCursorScreenPos().y; // Includes item spacing

			// The row spans all columns. But when columns are used, clip rect is limited to the current column,
			// so the clip rect (used for hovering tests and drawing) is temporarily expanded to the columns' host
			const ImRect hostClipRect = window->DC.CurrentColumns ? window->DC.CurrentColumns->HostInitialClipRect : window->ClipRect;
			const ImRect rowRect(ImVec2(hostClipRect.Min.x, rowStart.y - halfSpacingY), ImVec2(hostClipRect.Max.x, rowEndY - halfSpacingY));

			bool bDropped = false;
			ImGui::PushClipRect(hostClipRect.Min, hostClipRect.Max, false);
			if (ImGui::BeginDragDropTargetCustom(rowRect, ImGui::GetID("##ReorderDropTarget")))
			{
				constexpr ImGuiDragDropFlags acceptFlags = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(payloadType, acceptFlags))
				{
					const size_t srcIdx = *(const size_t*)payload->Data;

					const float splitY = bSplitByFirstLine ? (rowStart.y + ImGui::GetFrameHeight() * 0.5f) : (rowRect.Min.y + rowRect.Max.y) * 0.5f;
					const bool bInsertAfter = ImGui::GetMousePos().y >= splitY;
					const size_t insertIdx = bInsertAfter ? idx + 1 : idx; // Index in the array before the dragged element is removed
					const size_t dstIdx = insertIdx > srcIdx ? insertIdx - 1 : insertIdx;

					if (dstIdx != srcIdx)
					{
						const float lineY = bInsertAfter ? rowRect.Max.y : rowRect.Min.y;
						window->DrawList->AddLine(ImVec2(rowStart.x, lineY), ImVec2(rowRect.Max.x, lineY), ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.f);

						if (payload->IsDelivery())
						{
							outFrom = srcIdx;
							outTo = dstIdx;
							bDropped = true;
						}
					}
				}
				ImGui::EndDragDropTarget();
			}
			ImGui::PopClipRect();

			return bDropped;
		}

		// Tree node open states are stored by IDs that are based on element indices.
		// This moves open states of `Struct` elements together with the elements, so that an expanded element stays expanded after being moved.
		// Must be called with the same ID stack as the elements were drawn with (excluding the element's index)
		void MoveArrayElementOpenState(size_t from, size_t to)
		{
			const size_t first = glm::min(from, to);
			const size_t last = glm::max(from, to);

			ImGuiStorage* storage = ImGui::GetStateStorage();
			std::vector<ImGuiID> ids;
			std::vector<int> states;
			ids.reserve(last - first + 1);
			states.reserve(last - first + 1);
			for (size_t i = first; i <= last; ++i)
			{
				ImGui::PushID(int(i));
				ids.push_back(ImGui::GetID(s_StructTreeNodeID));
				ImGui::PopID();
				states.push_back(storage->GetInt(ids.back(), 0));
			}

			if (from < to)
				std::rotate(states.begin(), states.begin() + 1, states.end());
			else
				std::rotate(states.begin(), states.end() - 1, states.end());

			for (size_t i = 0; i < ids.size(); ++i)
				storage->SetInt(ids[i], states[i]);
		}

		bool HandlePublicField(std::string_view label, PublicField& field, MonoObject* instance, size_t fieldIndex, bool bRuntime, Entity entity, const std::function<void()>& customLabelCallback = {})
		{
			bool bChanged = false;
			switch (field.Type)
			{
				case FieldType::Int:
				case FieldType::UnsignedInt:
				{
					int value = bRuntime ? field.GetRuntimeValue<int>(instance, fieldIndex) : field.GetStoredValue<int>(fieldIndex);
					if (UI::PropertyDrag(label.data(), value, 1, 0, 0, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Float:
				{
					float value = bRuntime ? field.GetRuntimeValue<float>(instance, fieldIndex) : field.GetStoredValue<float>(fieldIndex);
					if (UI::PropertyDrag(label.data(), value, 1, 0, 0, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::String:
				{
					std::string value = bRuntime ? field.GetRuntimeValue<std::string>(instance, fieldIndex) : field.GetStoredValue<std::string>(fieldIndex);
					if (UI::PropertyText(label.data(), value, field.Tooltip, 0, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue<std::string>(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Vec2:
				{
					glm::vec2 value = bRuntime ? field.GetRuntimeValue<glm::vec2>(instance, fieldIndex) : field.GetStoredValue<glm::vec2>(fieldIndex);
					if (UI::PropertyDrag(label.data(), value, 1, 0, 0, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Vec3:
				{
					glm::vec3 value = bRuntime ? field.GetRuntimeValue<glm::vec3>(instance, fieldIndex) : field.GetStoredValue<glm::vec3>(fieldIndex);
					if (UI::PropertyDrag(label.data(), value, 1, 0, 0, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Vec4:
				{
					glm::vec4 value = bRuntime ? field.GetRuntimeValue<glm::vec4>(instance, fieldIndex) : field.GetStoredValue<glm::vec4>(fieldIndex);
					if (UI::PropertyDrag(label.data(), value, 1, 0, 0, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Bool:
				{
					bool value = bRuntime ? field.GetRuntimeValue<bool>(instance, fieldIndex) : field.GetStoredValue<bool>(fieldIndex);
					if (UI::Property(label.data(), value, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Color3:
				{
					glm::vec3 value = bRuntime ? field.GetRuntimeValue<glm::vec3>(instance, fieldIndex) : field.GetStoredValue<glm::vec3>(fieldIndex);
					if (UI::PropertyColor(label.data(), value, true, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Color4:
				{
					glm::vec4 value = bRuntime ? field.GetRuntimeValue<glm::vec4>(instance, fieldIndex) : field.GetStoredValue<glm::vec4>(fieldIndex);
					if (UI::PropertyColor(label.data(), value, true, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Enum:
				{
					int value = bRuntime ? field.GetRuntimeValue<int>(instance, fieldIndex) : field.GetStoredValue<int>(fieldIndex);
					if (UI::Combo(label.data(), value, field.EnumFields, value, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::NavAgentType:
				{
					uint32_t value = bRuntime ? field.GetRuntimeValue<uint32_t>(instance, fieldIndex) : field.GetStoredValue<uint32_t>(fieldIndex);
					if (UI::NavAgentTypeCombo(label.data(), value, true, field.Tooltip, {}, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::NavArea:
				{
					uint32_t value = bRuntime ? field.GetRuntimeValue<uint32_t>(instance, fieldIndex) : field.GetStoredValue<uint32_t>(fieldIndex);
					if (UI::NavAreaCombo(label.data(), value, field.Tooltip, customLabelCallback))
					{
						bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
						bChanged = true;
					}
					break;
				}
				case FieldType::Entity:
				{
					if (entity)
					{
						const auto& scene = entity.GetScene();
						GUID value = bRuntime ? field.GetRuntimeValue<GUID>(instance, fieldIndex) : field.GetStoredValue<GUID>(fieldIndex);
						Entity userEntity = scene->GetEntityByGUID(value);
						const bool bValid = userEntity.IsValid();
						int currentSelection = -1;
						int i = 0;

						const auto entities = scene->GetAllEntitiesWith<IDComponent, EntitySceneNameComponent>();
						std::vector<std::string> names;
						std::vector<GUID> ids;
						names.reserve(entities.size_hint());
						ids.reserve(entities.size_hint());

						for (const auto& [sceneEntity, idComp, nameComp] : entities.each())
						{
							if (sceneEntity == entity.GetEnttID())
								continue; // Don't show itself

							const auto& ID = idComp.ID;
							const auto& name = nameComp.GetName();
							ids.emplace_back(ID);
							names.emplace_back(name);

							if (bValid && (ID == value))
							{
								currentSelection = i;
							}
							i++;
						}

						const bool bComboChanged = UI::ComboWithNone(label.data(), currentSelection, names, currentSelection, {}, field.Tooltip, customLabelCallback);
						const bool bInvalidEntity = currentSelection == -1 && value != GUID(0, 0); // Can happen if an entity was removed from the scene
						if (bComboChanged || bInvalidEntity)
						{
							value = currentSelection == -1 ? GUID(0, 0) : ids[currentSelection];
							bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);
							bChanged = true;
						}
					}
					break;
				}

	#define AssetField_Case(type) \
					case FieldType::type:\
					{\
						GUID value = bRuntime ? field.GetRuntimeValue<GUID>(instance, fieldIndex) : field.GetStoredValue<GUID>(fieldIndex);\
						Ref<Asset> asset;\
						Ref<type> castedAsset;\
						if (AssetManager::Get(value, &asset))\
							castedAsset = Cast<type>(asset);\
						bool bPreviewClicked = false;\
						if (UI::DrawAssetSelection(label.data(), castedAsset, field.Tooltip, -1.f, GetAssetPreview(castedAsset), &bPreviewClicked, customLabelCallback))\
						{\
							value = castedAsset ? castedAsset->GetGUID() : GUID(0, 0);\
							bRuntime ? field.SetRuntimeValue(instance, value, fieldIndex) : field.SetStoredValue(value, fieldIndex);\
							bChanged = true;\
						}\
						if (bPreviewClicked && castedAsset && s_OpenAssetCallback)\
							s_OpenAssetCallback(castedAsset);\
						break;\
					}

				AssetField_Case(Asset);
				AssetField_Case(AssetTexture2D);
				AssetField_Case(AssetTextureCube);
				AssetField_Case(AssetStaticMesh);
				AssetField_Case(AssetSkeletalMesh);
				AssetField_Case(AssetAudio);
				AssetField_Case(AssetSoundGroup);
				AssetField_Case(AssetFont);
				AssetField_Case(AssetMaterial);
				AssetField_Case(AssetPhysicsMaterial);
				AssetField_Case(AssetEntity);
				AssetField_Case(AssetScene);
				AssetField_Case(AssetAnimation);
				AssetField_Case(AssetAnimationGraph);
				AssetField_Case(AssetParticleSystem);
				AssetField_Case(AssetAnimationBlendSpace);
				AssetField_Case(AssetBehaviorGraph);
	#undef AssetField_Case

				case FieldType::Struct:
				{
					constexpr ImGuiTreeNodeFlags treeFlags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap;

					ImGui::SetCursorPosX(ImGui::GetCursorPosX() - GetTreeNodeArrowOffset(treeFlags) * 0.5f + 5.f);
					ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
					// `SameLine()` places items at the Y of the first item on the line, which isn't the tree node
					// if something was drawn before it. So items that follow the node are explicitly aligned with it
					const float nodePosY = ImGui::GetCursorPosY();
					const bool bOpened = ImGui::TreeNodeEx(s_StructTreeNodeID, treeFlags, "%s", label.data());
					if (field.Tooltip.size())
					{
						ImGui::SameLine();
						ImGui::SetCursorPosY(nodePosY);
						UI::HelpMarker(field.Tooltip);
					}
					if (customLabelCallback)
					{
						// Tree nodes (without `ImGuiTreeNodeFlags_FramePadding`) are only as tall as a line of text.
						// Remove vertical frame padding so that buttons drawn by the callback (e.g. `Remove`) match the node's height
						ImGui::SameLine();
						ImGui::SetCursorPosY(nodePosY);
						ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 0.f));
						customLabelCallback();
						ImGui::PopStyleVar();
					}
					ImGui::NextColumn();

					const std::string_view typeName = GetShortTypeName(field.TypeName);
					ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
					ImGui::TextDisabled("%.*s", int(typeName.size()), typeName.data());
					ImGui::NextColumn();

					if (bOpened)
					{
						if (bRuntime)
						{
							// Structs are value types, so we get a boxed copy, modify it, and write it back if anything has changed.
							// `StructMembers` describe members and can be used with any boxed instance of the struct
							bChanged |= field.EditRuntimeStruct(instance, fieldIndex, [&field, &entity](MonoObject* boxedStruct)
							{
								bool bMembersChanged = false;
								for (auto& member : field.StructMembers)
									bMembersChanged |= UI::Property(member, boxedStruct, true, entity);
								return bMembersChanged;
							});
						}
						else
						{
							for (auto& member : field.GetStructMembers(fieldIndex))
								bChanged |= UI::Property(member, nullptr, false, entity);
						}
						ImGui::TreePop();
					}
					break;
				}
			}

			return bChanged;
		}

		// Trims `text` so that it fits into `maxWidth`, putting an ellipsis at the end when it doesn't fit.
		// The result is written into `outBuffer`.
		// Returns text size
		static ImVec2 FitTextToWidth(const std::string_view text, float maxWidth, std::string& outBuffer)
		{
			const char* textBegin = text.data();
			const char* textEnd = text.data() + text.size();

			ImVec2 textSize = ImGui::CalcTextSize(textBegin, textEnd, true);
			if (textSize.x <= maxWidth)
			{
				outBuffer = text;
				return textSize;
			}

			static const char* s_Ellipsis = "...";
			const float ellipsisWidth = ImGui::CalcTextSize(s_Ellipsis).x;

			// Find how much of the text fits into the width that's left once the ellipsis is accounted for
			const char* fitEnd = textBegin;
			ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), glm::max(0.f, maxWidth - ellipsisWidth), 0.f, textBegin, textEnd, &fitEnd);

			outBuffer.assign(textBegin, fitEnd);
			outBuffer += s_Ellipsis;
			textSize = ImGui::CalcTextSize(outBuffer.c_str(), NULL, true);

			return textSize;
		}
	}

	int TextResizeCallback(ImGuiInputTextCallbackData* data)
	{
		if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
		{
			// Resize string callback
			// If for some reason we refuse the new length (BufTextLen) and/or capacity (BufSize) we need to set them back to what we want.
			std::string* str = (std::string*)data->UserData;
			assert(data->Buf == str->c_str());
			str->resize(data->BufTextLen);
			data->Buf = str->data();
		}
		return 0;
	}

	ButtonType UI::DrawButtons(ButtonType buttons)
	{
		ButtonType pressedButton = ButtonType::None;

		if (HasFlags(buttons, ButtonType::OK))
		{
			if (ImGui::Button("OK", ImVec2(120, 0)))
			{
				pressedButton = ButtonType::OK;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SetItemDefaultFocus();
			ImGui::SameLine();
		}
		if (HasFlags(buttons, ButtonType::Yes))
		{
			if (ImGui::Button("Yes", ImVec2(120, 0)))
			{
				pressedButton = ButtonType::Yes;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
		}
		if (HasFlags(buttons, ButtonType::No))
		{
			if (ImGui::Button("No", ImVec2(120, 0)))
			{
				pressedButton = ButtonType::No;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
		}
		if (HasFlags(buttons, ButtonType::Cancel))
		{
			if (ImGui::Button("Cancel", ImVec2(120, 0)))
			{
				pressedButton = ButtonType::Cancel;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
		}
	
		return pressedButton;
	}

	void UpdateIDBuffer(const std::string_view label)
	{
		s_IDBuffer[0] = '#';
		s_IDBuffer[1] = '#';
		memset(s_IDBuffer + 2, 0, s_IDBufferSize - 2);

		for (int i = 0; i < (s_IDBufferSize - 2) && i < label.size(); ++i)
		{
			s_IDBuffer[i + 2] = label[i];
		}
	}

	const char* GetIDBuffer()
	{
		return s_IDBuffer;
	}

	void SetOpenAssetCallback(OpenAssetCallback callback)
	{
		s_OpenAssetCallback = std::move(callback);
	}

	const Ref<Eagle::Image> GetAssetPreview(const Ref<Asset>& asset)
	{
		if (!asset)
			return Texture2D::NoneIconTexture->GetImage();

		return ThumbnailCache::Get(asset);
	}

	void LoadFonts()
	{
		ImGuiIO& io = ImGui::GetIO();

		const Path regularFont = Application::GetCorePath() / "assets/fonts/opensans/OpenSans-Regular.ttf";
		const Path boldFont	   = Application::GetCorePath() / "assets/fonts/opensans/OpenSans-Bold.ttf";

		if (std::filesystem::exists(regularFont) && std::filesystem::exists(boldFont))
		{
			const float dpi = Application::Get().GetWindow().GetDPIScale();

			s_Fonts.Regular.Init(regularFont, dpi);
			s_Fonts.Bold.Init(boldFont, dpi);
			s_Fonts.Header.Init(regularFont, dpi);
			s_Fonts.Header2.Init(regularFont, dpi);

			for (uint32_t i = 0; i < FontContext::NumFonts; ++i)
			{
				if (s_Fonts.Fonts[i].Font == nullptr)
				{
					EG_CORE_ASSERT(!"One of the fonts is not initialized");
				}
			}

			if (s_Fonts.Regular.Font)
			{
				io.FontDefault = s_Fonts.Regular.Font;
				return;
			}
		}

		// Fallback path
		EG_CORE_WARN("UI fonts not found. Falling back to default.");

		ImFont* defaultFont = io.Fonts->AddFontDefault();
		for (uint32_t i = 0; i < FontContext::NumFonts; ++i)
		{
			s_Fonts.Fonts[i].Font = defaultFont;
			s_Fonts.Fonts[i].BaseSize = defaultFont->LegacySize;
		}

		io.FontDefault = defaultFont;
	}

	void PushFontRegular(float overrideFontSize)
	{
		auto& data = s_Fonts.Regular;
		ImGui::PushFont(data.Font, overrideFontSize <= 0 ? data.BaseSize : overrideFontSize);
	}

	void PushFontHeader(float overrideFontSize)
	{
		auto& data = s_Fonts.Header;
		ImGui::PushFont(data.Font, overrideFontSize <= 0 ? data.BaseSize : overrideFontSize);
	}

	void PushFontHeader2(float overrideFontSize)
	{
		auto& data = s_Fonts.Header2;
		ImGui::PushFont(data.Font, overrideFontSize <= 0 ? data.BaseSize : overrideFontSize);
	}

	void PushFontBold(float overrideFontSize)
	{
		auto& data = s_Fonts.Bold;
		ImGui::PushFont(data.Font, overrideFontSize <= 0 ? data.BaseSize : overrideFontSize);
	}

	void PopFont()
	{
		ImGui::PopFont();
	}

	bool DrawVec3Control(const std::string_view label, glm::vec3& values, const glm::vec3& resetValues /* = glm::vec3{ 0.f }*/, float columnWidth /*= 100.f*/, bool bReturnOnEnter /* = false */)
	{
		bool bValueChanged = false;
		ImGuiIO& io = ImGui::GetIO();
		ImFont* boldFont = s_Fonts.Bold.Font ? s_Fonts.Bold.Font : io.Fonts->Fonts[0];

		ImGui::PushID(label.data());

		ImGui::Columns(2, nullptr, false);
		ImGui::SetColumnWidth(0, columnWidth);
		ImGui::Text(label.data());
		ImGui::NextColumn();

		ImGui::PushMultiItemsWidths(3, ImGui::CalcItemWidth());
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ 0.f, 0.f });

		float lineHeight = (GImGui->FontBaked->Size * boldFont->Scale) + GImGui->Style.FramePadding.y * 2.f;
		ImVec2 buttonSize = { lineHeight + 3.f, lineHeight };

		//X
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.8f, 0.1f, 0.15f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.9f, 0.2f, 0.2f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.8f, 0.1f, 0.15f, 1.f });
		ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
		ImGui::PushFont(boldFont);
		if (ImGui::Button("X", buttonSize))
		{
			values.x = resetValues.x;
			bValueChanged = true;
		}
		ImGui::PopFont();
		ImGui::PopItemFlag();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		if (ImGui::DragFloat("##X", &values.x, 0.1f, 0.f, 0.f, "%.4f"))
		{
			if (!bReturnOnEnter)
				bValueChanged = true;
		}
		if (bReturnOnEnter)
			bValueChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::PopItemWidth();
		UI::Tooltip(std::to_string(values.x));
		ImGui::SameLine();

		//Y
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.2f, 0.7f, 0.2f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.3f, 0.8f, 0.3f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.2f, 0.7f, 0.2f, 1.f });
		ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
		ImGui::PushFont(boldFont);
		if (ImGui::Button("Y", buttonSize))
		{
			values.y = resetValues.y;
			bValueChanged = true;
		}
		ImGui::PopFont();
		ImGui::PopItemFlag();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		if (ImGui::DragFloat("##Y", &values.y, 0.1f, 0.f, 0.f, "%.4f"))
		{
			if (!bReturnOnEnter)
				bValueChanged = true;
		}
		if (bReturnOnEnter)
			bValueChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::PopItemWidth();
		UI::Tooltip(std::to_string(values.y));
		ImGui::SameLine();

		//Z
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.1f, 0.25f, 0.8f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.2f, 0.35f, 0.9f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.1f, 0.25f, 0.8f, 1.f });
		ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
		ImGui::PushFont(boldFont);
		if (ImGui::Button("Z", buttonSize))
		{
			values.z = resetValues.z;
			bValueChanged = true;
		}
		ImGui::PopFont();
		ImGui::PopItemFlag();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		if (ImGui::DragFloat("##Z", &values.z, 0.1f, 0.f, 0.f, "%.4f"))
		{
			if (!bReturnOnEnter)
				bValueChanged = true;
		}
		if (bReturnOnEnter)
			bValueChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::PopItemWidth();
		UI::Tooltip(std::to_string(values.z));

		ImGui::PopStyleVar();

		ImGui::Columns(1);

		ImGui::PopID();

		return bValueChanged;
	}

	bool DrawQuatControl(const std::string_view label, glm::quat& values, const glm::quat& resetValues, float columnWidth, bool bReturnOnEnter)
	{
		bool bValueChanged = false;
		ImGuiIO& io = ImGui::GetIO();
		ImFont* boldFont = s_Fonts.Bold.Font ? s_Fonts.Bold.Font : io.Fonts->Fonts[0];

		ImGui::PushID(label.data());

		ImGui::Columns(2, nullptr, false);
		ImGui::SetColumnWidth(0, columnWidth);
		ImGui::Text(label.data());
		ImGui::NextColumn();

		ImGui::PushMultiItemsWidths(4, ImGui::CalcItemWidth());
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ 0.f, 0.f });

		float lineHeight = (GImGui->FontBaked->Size * boldFont->Scale) + GImGui->Style.FramePadding.y * 2.f;
		ImVec2 buttonSize = { lineHeight + 3.f, lineHeight };

		//X
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.8f, 0.1f, 0.15f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.9f, 0.2f, 0.2f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.8f, 0.1f, 0.15f, 1.f });
		ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
		ImGui::PushFont(boldFont);
		if (ImGui::Button("X", buttonSize))
		{
			values.x = resetValues.x;
			bValueChanged = true;
		}
		ImGui::PopFont();
		ImGui::PopItemFlag();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		if (ImGui::DragFloat("##X", &values.x, 0.01f, 0.f, 0.f, "%.4f"))
		{
			if (!bReturnOnEnter)
				bValueChanged = true;
		}
		if (bReturnOnEnter)
			bValueChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::PopItemWidth();
		UI::Tooltip(std::to_string(values.x));
		ImGui::SameLine();

		//Y
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.2f, 0.7f, 0.2f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.3f, 0.8f, 0.3f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.2f, 0.7f, 0.2f, 1.f });
		ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
		ImGui::PushFont(boldFont);
		if (ImGui::Button("Y", buttonSize))
		{
			values.y = resetValues.y;
			bValueChanged = true;
		}
		ImGui::PopFont();
		ImGui::PopItemFlag();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		if (ImGui::DragFloat("##Y", &values.y, 0.01f, 0.f, 0.f, "%.4f"))
		{
			if (!bReturnOnEnter)
				bValueChanged = true;
		}
		if (bReturnOnEnter)
			bValueChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::PopItemWidth();
		UI::Tooltip(std::to_string(values.y));
		ImGui::SameLine();

		//Z
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.1f, 0.25f, 0.8f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.2f, 0.35f, 0.9f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.1f, 0.25f, 0.8f, 1.f });
		ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
		ImGui::PushFont(boldFont);
		if (ImGui::Button("Z", buttonSize))
		{
			values.z = resetValues.z;
			bValueChanged = true;
		}
		ImGui::PopFont();
		ImGui::PopItemFlag();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		if (ImGui::DragFloat("##Z", &values.z, 0.01f, 0.f, 0.f, "%.4f"))
		{
			if (!bReturnOnEnter)
				bValueChanged = true;
		}
		if (bReturnOnEnter)
			bValueChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::PopItemWidth();
		UI::Tooltip(std::to_string(values.z));
		ImGui::SameLine();

		//W
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.8f, 0.8f, 0.8f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{ 0.9f, 0.9f, 0.9f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{ 0.8f, 0.8f, 0.8f, 1.f });
		ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
		ImGui::PushFont(boldFont);
		if (ImGui::Button("W", buttonSize))
		{
			values.w = resetValues.w;
			bValueChanged = true;
		}
		ImGui::PopFont();
		ImGui::PopItemFlag();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();
		if (ImGui::DragFloat("##W", &values.w, 0.01f, 0.f, 0.f, "%.4f"))
		{
			if (!bReturnOnEnter)
				bValueChanged = true;
		}
		if (bReturnOnEnter)
			bValueChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::PopItemWidth();
		UI::Tooltip(std::to_string(values.w));

		ImGui::PopStyleVar();

		ImGui::Columns(1);

		ImGui::PopID();

		if (bValueChanged)
		{
			if (glm::all(glm::epsilonEqual(values, glm::quat(0, 0, 0, 0), 0.001f)))
				values.w = 1.f;
			values = glm::normalize(values);
		}

		return bValueChanged;
	}

	void PushPropertyMaxValueWidth(float width)
	{
		s_PropertyMaxValueWidths.push_back(glm::max(width, 0.f));
	}

	void PopPropertyMaxValueWidth()
	{
		EG_CORE_ASSERT(!s_PropertyMaxValueWidths.empty(), "PopPropertyMaxValueWidth() without PushPropertyMaxValueWidth()");
		if (!s_PropertyMaxValueWidths.empty())
			s_PropertyMaxValueWidths.pop_back();
	}

	float GetPropertyMaxValueWidth()
	{
		return s_PropertyMaxValueWidths.empty() ? 0.f : s_PropertyMaxValueWidths.back();
	}

	void PushPropertyValueWidth()
	{
		const float maxWidth = GetPropertyMaxValueWidth();
		ImGui::PushItemWidth(maxWidth > 0.f ? glm::min(maxWidth, ImGui::GetContentRegionAvail().x) : -1.f);
	}

	void PopPropertyValueWidth()
	{
		ImGui::PopItemWidth();
	}

	void BeginPropertyGrid(const std::string_view gridName)
	{
		ImGui::PushID(gridName.data());
		ImGui::Columns(2);
	}

	void EndPropertyGrid()
	{
		ImGui::Columns(1);
		ImGui::PopID();
	}

	bool Property(const std::string_view label, bool& value, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::SameLine();
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::Checkbox(s_IDBuffer, &value);

		PopPropertyValueWidth();
		ImGui::NextColumn();

		return bModified;
	}

	bool Property(const std::string_view label, const std::vector<std::string>& customLabels, bool* values, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();
		
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		const size_t count = customLabels.size();

		// It's done that way because for some reason `text` and `checkbox` are misaligned
		if (count)
		{
			size_t i = 0;
			UpdateIDBuffer(std::string(label) + customLabels[i]);
			ImGui::Text(customLabels[i].c_str());
			ImGui::SameLine();
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3.f);
			bModified |= ImGui::Checkbox(s_IDBuffer, &values[i]);
			if (i != (count - 1))
				ImGui::SameLine();
		}

		for (size_t i = 1; i < count; ++i)
		{	
			UpdateIDBuffer(std::string(label) + customLabels[i]);
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3.f);
			ImGui::Text(customLabels[i].c_str());
			ImGui::SameLine();
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3.f);
			bModified |= ImGui::Checkbox(s_IDBuffer, &values[i]);
			if (i != (count - 1))
				ImGui::SameLine();
		}

		PopPropertyValueWidth();
		ImGui::NextColumn();

		return bModified;
	}

	bool PropertyText(const std::string_view label, std::string& value, const std::string_view helpMessage, ImGuiInputTextFlags flags, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		if (UI::InputText(s_IDBuffer, value, flags))
			bModified = true;
		ImGui::SetItemKeyOwner(ImGuiMod_Alt);

		PopPropertyValueWidth();
		ImGui::NextColumn();

		return bModified;
	}

	bool PropertyTextMultiline(const std::string_view label, std::string& value, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		if (ImGui::InputTextMultiline(s_IDBuffer, value.data(), value.length() + 1, ImVec2{ 0, 0 }, ImGuiInputTextFlags_CtrlEnterForNewLine | ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_AllowTabInput, TextResizeCallback, &value))
			bModified = true;
		ImGui::SetItemKeyOwner(ImGuiMod_Alt);

		PopPropertyValueWidth();
		ImGui::NextColumn();

		return bModified;
	}

	bool PropertyText(const std::string_view label, std::vector<std::string>& values, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::PushID(s_IDBuffer);

		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();

		{
			if (ImGui::Button("Remove"))
			{
				values.pop_back();
				bModified = true;
			}
			ImGui::SameLine();
			if (ImGui::Button("Add"))
			{
				values.emplace_back();
				bModified = true;
			}
		}

		if (!values.empty())
			ImGui::NextColumn();
		PushPropertyValueWidth();
		
		size_t i = 1;
		for (auto& value : values)
		{
			ImGui::Text(("\tElement #" + std::to_string(i++)).c_str());
			ImGui::NextColumn();
			ImGui::PushID(&value);

			if (ImGui::InputText(s_IDBuffer, value.data(), value.length() + 1, ImGuiInputTextFlags_CallbackResize, TextResizeCallback, &value))
				bModified = true;
			if (ImGui::IsItemActive())
				ImGui::SetItemKeyOwner(ImGuiMod_Alt);

			ImGui::NextColumn();
			ImGui::PopID();
		}

		PopPropertyValueWidth();
		if (values.empty())
			ImGui::NextColumn();

		ImGui::PopID();

		return bModified;
	}

	bool Property(PublicField& field, MonoObject* instance, bool bRuntime, Entity entity)
	{
		if (bRuntime && !instance)
		{
			EG_CORE_ASSERT(false, "Instance must be valid if it's a runtime");
			return false;
		}
		bool bChanged = false;
		ImGui::PushID(field.FullName.c_str());

		if (field.bArray)
		{
			constexpr ImGuiTreeNodeFlags treeFlags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;

			size_t arrayLength = bRuntime ? field.GetRuntimeArrayLength(instance) : field.ArrayLength;
			const std::string elementsStr = "Elements: " + std::to_string(arrayLength);

			// Drag & drop payload type used for reordering elements. It's unique per array (the ID stack contains the field's name and its parents),
			// so that elements can't be dropped into other arrays (including nested ones)
			char reorderPayloadType[32];
			snprintf(reorderPayloadType, sizeof(reorderPayloadType), "EG_ArrayElem_%08X", ImGui::GetID("##ArrayReorder"));

			// Calculate `collapser arrow width` offset
			// in order to move a tree to the left so that children names are all aligned vertically
			const float treeOffsetX = GetTreeNodeArrowOffset(treeFlags);

			ImGui::SetCursorPosX(ImGui::GetCursorPosX() - treeOffsetX * 0.5f + 5.f);
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
			const bool arrayTreeOpened = ImGui::TreeNodeEx(field.UIName.data(), treeFlags, field.UIName.data());
			ImGui::NextColumn();
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
			ImGui::Text(elementsStr.c_str());
			ImGui::SameLine();
			if (ImGui::Button("+"))
			{
				bRuntime ? field.AppendRuntimeArrayElement(instance) : field.AppendArrayElement();
				bChanged = true;
			}
			ImGui::SameLine();
			if (ImGui::Button("Clear"))
			{
				bRuntime ? field.ClearRuntimeArray(instance) : field.ClearArray();
				arrayLength = 0;
				bChanged = true;
			}
			ImGui::NextColumn();

			if (arrayTreeOpened)
			{
				constexpr size_t invalidIdx = -1;
				size_t idxToRemove = invalidIdx;
				size_t moveFrom = invalidIdx;
				size_t moveTo = invalidIdx;
				const bool bStruct = field.Type == FieldType::Struct;
				for (size_t i = 0; i < arrayLength; ++i)
				{
					ImGui::PushID(int(i));
					const ImVec2 rowStart = ImGui::GetCursorScreenPos();

					// The `Remove` button is drawn on the element's label line, so the drag handle is lined up with it
					const float handleWidth = GetArrayElementDragHandleWidth();
					ImRect handleRect(rowStart, ImVec2(rowStart.x + handleWidth, rowStart.y + ImGui::GetFrameHeight()));
					auto customLabelFunc = [&idxToRemove, &handleRect, i]()
					{
						if (ImGui::Button("Remove"))
						{
							idxToRemove = i;
						}
						handleRect.Min.y = ImGui::GetItemRectMin().y;
						handleRect.Max.y = ImGui::GetItemRectMax().y;
					};

					// Reserve space for the drag handle. It's drawn after the element, see `DrawArrayElementDragHandle()`.
					// Structs shift their tree node to the left so that the collapser arrow hangs outside of the labels column.
					// Compensate for it so that the arrow doesn't overlap the handle
					const float structArrowOffset = bStruct ? (GetTreeNodeArrowOffset(ImGuiTreeNodeFlags_None) * 0.5f - 5.f) : 0.f;
					ImGui::SetCursorPosX(ImGui::GetCursorPosX() + handleWidth + ImGui::GetStyle().ItemInnerSpacing.x + structArrowOffset);

					bChanged |= HandlePublicField('[' + std::to_string(i) + ']', field, instance, i, bRuntime, entity, customLabelFunc);
					DrawArrayElementDragHandle(reorderPayloadType, i, handleRect);

					ArrayElementDropTarget(reorderPayloadType, i, rowStart, bStruct, moveFrom, moveTo);
					ImGui::PopID();
				}

				const bool bMove = (moveFrom != invalidIdx) && (idxToRemove == invalidIdx); // Can't do both in the same frame since indices would get invalidated
				if (bMove && bStruct)
					MoveArrayElementOpenState(moveFrom, moveTo); // Must be called before `TreePop()` so that the ID stack matches
				ImGui::TreePop();

				if (idxToRemove != invalidIdx)
				{
					bRuntime ? field.RemoveRuntimeArrayElement(instance, idxToRemove) : field.RemoveArrayElement(idxToRemove);
					bChanged = true;
				}
				else if (bMove)
				{
					bRuntime ? field.MoveRuntimeArrayElement(instance, moveFrom, moveTo) : field.MoveArrayElement(moveFrom, moveTo);
					bChanged = true;
				}
			}
		}
		else
		{
			bChanged |= HandlePublicField(field.UIName, field, instance, 0, bRuntime, entity);
		}

		ImGui::PopID();
		return bChanged;
	}

	bool Text(const std::string_view label, const std::string_view text, const std::string_view helpMessage)
	{
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(text.data());
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return false;
	}

	bool TextLink(const std::string_view text, const std::string_view url)
	{
		return ImGui::TextLinkOpenURL(text.data(), url.data());
	}

	bool BulletLink(const std::string_view text, const std::string_view url)
	{
		ImGui::Bullet();
		ImGui::SameLine();

		return TextLink(text, url);
	}

	bool PropertyDrag(const std::string_view label, int32_t& value, float speed, int min, int max, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();
		bModified = ImGui::DragInt(s_IDBuffer, &value, speed, min, max);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyDrag(const std::string_view label, glm::ivec2& value, float speed, int min, int max, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();
		bModified = ImGui::DragInt2(s_IDBuffer, glm::value_ptr(value), speed, min, max);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyDrag(const std::string_view label, uint32_t& value, float speed, int min, int max, const std::string_view helpMessage)
	{
		int temp = (int)value;
		const bool bChanged = PropertyDrag(label, temp, speed, min, max, helpMessage);
		if (bChanged)
			value = uint32_t(glm::max(temp, 0)); // Clamp negatives to 0 so that we don't overflow
		return bChanged;
	}

	bool PropertyDrag(const std::string_view label, glm::uvec2& value, float speed, int min, int max, const std::string_view helpMessage)
	{
		glm::ivec2 temp = glm::ivec2(value);
		const bool bChanged = PropertyDrag(label, temp, speed, min, max, helpMessage);
		if (bChanged)
			value = glm::uvec2(glm::max(temp, 0)); // Clamp negatives to 0 so that we don't overflow
		return bChanged;
	}

	bool PropertyDrag(const std::string_view label, float& value, float speed, float min, float max, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::DragFloat(s_IDBuffer, &value, speed, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyDrag(const std::string_view label, glm::vec2& value, float speed, float min, float max, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::DragFloat2(s_IDBuffer, &value.x, speed, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyDrag(const std::string_view label, glm::vec3& value, float speed, float min, float max, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::DragFloat3(s_IDBuffer, &value.x, speed, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyDrag(const std::string_view label, glm::vec4& value, float speed, float min, float max, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::DragFloat4(s_IDBuffer, &value.x, speed, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyDrag(const std::string_view label, glm::ivec3& value, float speed, int min, int max, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::DragInt3(s_IDBuffer, &value.x, speed, min, max);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyDrag(const std::string_view label, glm::uvec3& value, float speed, int min, int max, const std::string_view helpMessage)
	{
		glm::ivec3 temp = value;
		const bool bChanged = PropertyDrag(label, temp, speed, min, max, helpMessage);
		if (bChanged)
			value = glm::uvec3(glm::max(temp, 0)); // Clamp negatives to 0 so that we don't overflow
		return bChanged;
	}

	bool PropertyCustom(const std::string_view label, const std::function<bool(const char*)>& callback, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		bModified = callback(s_IDBuffer);
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertySlider(const std::string_view label, int& value, int min, int max, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::SliderInt(s_IDBuffer, &value, min, max);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertySlider(const std::string_view label, uint32_t& value, int min, int max, const std::string_view helpMessage)
	{
		int temp = (int)value;
		const bool bChanged = PropertySlider(label, temp, min, max, helpMessage);
		if (bChanged)
			value = uint32_t(glm::max(temp, 0)); // Clamp negatives to 0 so that we don't overflow
		return bChanged;
	}

	bool PropertySlider(const std::string_view label, float& value, float min, float max, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::SliderFloat(s_IDBuffer, &value, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertySlider(const std::string_view label, glm::vec2& value, float min, float max, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::SliderFloat2(s_IDBuffer, &value.x, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertySlider(const std::string_view label, glm::vec3& value, float min, float max, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::SliderFloat3(s_IDBuffer, &value.x, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertySlider(const std::string_view label, glm::vec4& value, float min, float max, const std::string_view helpMessage)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bModified = ImGui::SliderFloat4(s_IDBuffer, &value.x, min, max, s_FloatFormat);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyColor(const std::string_view label, glm::vec3& value, bool bHDR, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		ImGuiColorEditFlags flags = 0;
		if (bHDR)
			flags = ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float;

		bModified = ImGui::ColorEdit3(s_IDBuffer, &value.x, flags);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyColor(const std::string_view label, glm::vec4& value, bool bHDR, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		bool bModified = false;

		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		ImGuiColorEditFlags flags = 0;
		if (bHDR)
			flags = ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float;

		bModified = ImGui::ColorEdit4(s_IDBuffer, &value.x, flags);
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool PropertyBitMask(const std::string_view label, uint32_t& value, const std::vector<std::pair<std::string, uint32_t>>& masks, const std::string_view helpMessage)
	{
		bool bModified = false;

		ImGui::PushID(label.data());
		for (const auto& maskInfo : masks)
		{
			const auto& name = maskInfo.first;
			const auto& mask = maskInfo.second;

			bool bChecked = mask & value;
			if (UI::Property(name, bChecked))
			{
				// If it was checked, add the mask, otherwise remove it
				SetFlag(value, mask, bChecked);
				bModified = true;
			}
		}
		ImGui::PopID();

		return bModified;
	}

	bool InputFloat(const std::string_view label, float& value, float step, float stepFast, const std::string_view helpMessage)
	{
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bool result = ImGui::InputFloat(s_IDBuffer, &value, step, stepFast);

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return result;
	}

	bool InputDouble(const std::string_view label, double& value, double step, double stepFast, const std::string_view helpMessage)
	{
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bool result = ImGui::InputDouble(s_IDBuffer, &value, step, stepFast);

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return result;
	}

	bool InputText(const std::string_view label, std::string& value, ImGuiInputTextFlags flags, const std::string_view helpMessage)
	{
		const bool bChanged = ImGui::InputText(label.data(), value.data(), value.length() + 1, flags | ImGuiInputTextFlags_CallbackResize, UI::TextResizeCallback, &value);
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		return bChanged;
	}

	bool InputTextWithHint(const std::string_view label, std::string& value, std::string_view hint, ImGuiInputTextFlags flags, const std::string_view helpMessage)
	{
		const bool bChanged = ImGui::InputTextWithHint(label.data(), hint.data(), value.data(), value.length() + 1, flags | ImGuiInputTextFlags_CallbackResize, UI::TextResizeCallback, &value);
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		return bChanged;
	}

	bool InputTextMultiline(const std::string_view label, std::string& value, ImGuiInputTextFlags flags, const std::string_view helpMessage)
	{
		constexpr ImGuiInputTextFlags defaultFlags = ImGuiInputTextFlags_CtrlEnterForNewLine | ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_AllowTabInput;

		const bool bChanged = ImGui::InputTextMultiline(label.data(), value.data(), value.length() + 1, ImVec2(0, 0), defaultFlags | ImGuiInputTextFlags_CallbackResize, UI::TextResizeCallback, &value);
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		return bChanged;
	}

	bool PushTreeNode(const std::string_view label, bool bOpenedByDefault, bool bFramed, const std::string_view helpMessage, uint64_t uniqueID)
	{
		ImGuiTreeNodeFlags treeFlags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap;
		treeFlags |= bFramed ? ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_FramePadding : 0;
		treeFlags |= bOpenedByDefault ? ImGuiTreeNodeFlags_DefaultOpen : 0;

		const bool bOpened = uniqueID == 0 ? ImGui::TreeNodeEx(label.data(), treeFlags) : ImGui::TreeNodeEx((void*)uniqueID, treeFlags, label.data());
		if (!helpMessage.empty())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}

		return bOpened;
	}

	void PopTreeNode()
	{
		ImGui::TreePop();
	}

	bool Combo(const std::string_view label, uint32_t currentSelection, const std::vector<std::string>& options, size_t optionsSize, int& outSelectedIndex, const std::vector<std::string>& tooltips, const std::string_view helpMessage)
	{
		currentSelection = glm::clamp(currentSelection, 0u, uint32_t(optionsSize) - 1u);
		const std::string_view currentString = options[currentSelection];
		size_t tooltipsSize = tooltips.size();
		bool bModified = false;
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		if (ImGui::BeginCombo(s_IDBuffer, currentString.data()))
		{
			for (int i = 0; i < optionsSize; ++i)
			{
				bool isSelected = (currentString == options[i]);

				if (ImGui::Selectable(options[i].c_str(), isSelected))
				{
					bModified = true;
					outSelectedIndex = i;
				}

				if (i < tooltipsSize)
					if (!tooltips[i].empty())
						Tooltip(tooltips[i]);

				if (isSelected)
				{
					ImGui::SetItemDefaultFocus();
				}
			}
			ImGui::EndCombo();
		}

		if (currentSelection < tooltipsSize)
			if (!tooltips[currentSelection].empty())
				Tooltip(tooltips[currentSelection]);

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool Combo(const std::string_view label, uint32_t currentSelection, const std::vector<std::string>& options, int& outSelectedIndex, const std::vector<std::string>& tooltips, const std::string_view helpMessage)
	{
		return Combo(label, currentSelection, options, options.size(), outSelectedIndex, tooltips, helpMessage);
	}

	bool ComboWithNone(const std::string_view label, int currentSelectionIndex, const std::vector<std::string>& options, int& outSelectedIndex, const std::vector<std::string>& tooltips, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		size_t tooltipsSize = tooltips.size();
		bool bModified = false;
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		const bool bNoneSelected = currentSelectionIndex == -1;
		const std::string& currentString = bNoneSelected ? "None" : options[currentSelectionIndex];
		if (ImGui::BeginCombo(s_IDBuffer, currentString.c_str()))
		{
			// None
			{
				ImGui::PushID(-1);
				if (ImGui::Selectable("None", bNoneSelected))
				{
					bModified = true;
					outSelectedIndex = -1;
				}

				if (bNoneSelected)
					ImGui::SetItemDefaultFocus();
				ImGui::PopID();
			}

			for (int i = 0; i < options.size(); ++i)
			{
				bool isSelected = currentSelectionIndex == i;
				ImGui::PushID(i);

				if (ImGui::Selectable(options[i].c_str(), isSelected))
				{
					bModified = true;
					outSelectedIndex = i;
				}

				if (i < tooltipsSize)
					if (!tooltips[i].empty())
						Tooltip(tooltips[i]);

				if (isSelected)
				{
					ImGui::SetItemDefaultFocus();
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}

		if (currentSelectionIndex < tooltipsSize)
			if (!tooltips[currentSelectionIndex].empty())
				Tooltip(tooltips[currentSelectionIndex]);

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool ComboWithNone(const std::string_view label, std::string& moduleName, const std::map<std::string, EntityScriptClass>& entityClasses)
	{
		const bool bNoneSelected = moduleName.empty() || !ScriptEngine::ModuleExists(moduleName);
		const char* currentName = bNoneSelected ? "None" : moduleName.c_str();

		bool bModified = false;
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		ImGui::NextColumn();
		PushPropertyValueWidth();

		if (ImGui::BeginCombo(s_IDBuffer, currentName))
		{
			// None
			{
				ImGui::PushID(-1);
				if (ImGui::Selectable("None", bNoneSelected))
				{
					moduleName = "";
					bModified = true;
				}

				if (bNoneSelected)
					ImGui::SetItemDefaultFocus();
				ImGui::PopID();
			}
			
			int i = 0;
			for (const auto& [name, data] : entityClasses)
			{
				const bool isSelected = name == moduleName;
				ImGui::PushID(i++);

				if (ImGui::Selectable(name.c_str(), isSelected))
				{
					moduleName = name;
					bModified = true;
				}

				if (!data.ClassData.Tooltip.empty())
				{
					ImGui::SameLine();
					UI::HelpMarker(data.ClassData.Tooltip);
				}

				if (isSelected)
				{
					ImGui::SetItemDefaultFocus();
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool NavAgentTypeCombo(const std::string_view label, uint32_t& agentTypeID, bool bAllowAuto, const std::string_view helpMessage,
		const std::function<std::string(uint32_t)>& getDisabledReason, const std::function<void()>& customLabelCallback)
	{
		constexpr const char* autoName = "Auto";
		const AINavigation::AgentType* currentType = Project::FindNavAgentType(agentTypeID);
		const bool bAuto = bAllowAuto && agentTypeID == AINavigation::AutoAgentTypeID;
		const bool bInvalid = agentTypeID == AINavigation::InvalidAgentTypeID;
		const bool bUnknown = !currentType && !bAuto;
		const std::string currentName = currentType ? currentType->Name : bAuto ? autoName : bInvalid ? "Invalid" : std::format("Unknown (ID {})", agentTypeID);

		bool bModified = false;
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		// A type that the project doesn't have is kept until another one is picked
		constexpr ImVec4 unknownColor = ImVec4(1.f, 0.8f, 0.2f, 1.f);
		if (bUnknown)
			ImGui::PushStyleColor(ImGuiCol_Text, unknownColor);
		const bool bOpened = ImGui::BeginCombo(s_IDBuffer, currentName.c_str());
		if (bUnknown)
		{
			ImGui::PopStyleColor();
			if (ImGui::IsItemHovered())
			{
				if (bInvalid)
					ImGui::SetTooltip("The agent type is invalid");
				else
					ImGui::SetTooltip("The project doesn't have an agent type with ID %u", agentTypeID);
			}
		}

		if (bOpened)
		{
			auto Option = [&bModified, &agentTypeID, &getDisabledReason](const char* name, uint32_t id, bool bSelected)
			{
				const std::string disabledReason = getDisabledReason ? getDisabledReason(id) : std::string();
				const bool bDisabled = !disabledReason.empty();

				ImGui::PushID(int(id));
				if (bDisabled)
					UI::PushItemDisabled();
				if (ImGui::Selectable(name, bSelected) && !bDisabled)
				{
					bModified = id != agentTypeID;
					agentTypeID = id;
				}
				if (bDisabled)
				{
					UI::PopItemDisabled();
					if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
						ImGui::SetTooltip("%s", disabledReason.c_str());
				}
				if (bSelected)
					ImGui::SetItemDefaultFocus();
				ImGui::PopID();
			};

			if (bAllowAuto)
				Option(autoName, AINavigation::AutoAgentTypeID, bAuto);
			for (const AINavigation::AgentType& type : Project::GetNavAgentTypes())
				Option(type.Name.c_str(), type.ID, currentType == &type);

			ImGui::EndCombo();
		}

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool NavAreaCombo(const std::string_view label, uint32_t& areaID, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		const auto& areas = Project::GetNavAreas();

		auto current = std::find_if(areas.begin(), areas.end(), [areaID](const auto& area) { return area.ID == areaID; });
		const bool bUnknown = current == areas.end();
		const std::string currentName = bUnknown ? std::format("Unknown (ID {})", areaID) : current->Name;

		bool bModified = false;
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		constexpr ImVec4 unknownColor = ImVec4(1.f, 0.8f, 0.2f, 1.f);
		if (bUnknown)
			ImGui::PushStyleColor(ImGuiCol_Text, unknownColor);

		const bool bOpened = ImGui::BeginCombo(s_IDBuffer, currentName.c_str());
		if (bUnknown)
		{
			ImGui::PopStyleColor();
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("The project doesn't have a nav area with ID %u", areaID);
		}

		if (bOpened)
		{
			for (const auto& area : areas)
			{
				ImGui::PushID(int(area.ID));
				const bool bSelected = area.ID == areaID;
				if (ImGui::Selectable(area.Name.c_str(), bSelected))
				{
					bModified = area.ID != areaID;
					areaID = area.ID;
				}

				if (bSelected)
					ImGui::SetItemDefaultFocus();

				ImGui::PopID();
			}
			ImGui::EndCombo();
		}

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool Combo(const std::string_view label, int currentValue, const ScriptEnumFields& fields, int& outSelectedValue, const std::string_view helpMessage, const std::function<void()>& customLabelCallback)
	{
		std::string_view currentString;
		for (auto& [value, data] : fields)
		{
			if (value == currentValue)
				currentString = data.Name;
		}

		bool bModified = false;
		UpdateIDBuffer(label);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
		}
		if (customLabelCallback)
		{
			ImGui::SameLine();
			customLabelCallback();
		}
		ImGui::NextColumn();
		PushPropertyValueWidth();

		if (ImGui::BeginCombo(s_IDBuffer, currentString.data()))
		{
			for (auto& [value, data] : fields)
			{
				bool isSelected = (currentValue == value);

				if (ImGui::Selectable(data.Name.c_str(), isSelected))
				{
					bModified = true;
					outSelectedValue = value;
				}

				if (!data.Tooltip.empty())
				{
					ImGui::SameLine();
					UI::HelpMarker(data.Tooltip);
				}

				if (isSelected)
				{
					ImGui::SetItemDefaultFocus();
				}
			}
			ImGui::EndCombo();
		}

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool Button(const std::string_view label, const std::string_view buttonText, const ImVec2& size)
	{
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		ImGui::Text(label.data());
		ImGui::SameLine();
		ImGui::NextColumn();
		PushPropertyValueWidth();

		bool result = ImGui::Button(buttonText.data(), size);

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return result;
	}

	void Tooltip(const std::string_view tooltip)
	{
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay))
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
			ImGui::TextUnformatted(tooltip.data());
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	void TextWithSeparator(const std::string_view text, float thickness, const std::string_view helpMessage)
	{
		const int columns = ImGui::GetColumnsCount();
		ImGui::Columns(1);

		auto* window = ImGui::GetCurrentWindow();
		const auto& style = ImGui::GetStyle();
		
		ImVec4 textColor = style.Colors[ImGuiCol_Text];
		textColor.x *= 0.75f;
		textColor.y *= 0.75f;
		textColor.z *= 0.75f;

		ImGui::PushStyleColor(ImGuiCol_Text, textColor);
		ImGui::Text(text.data());
		ImGui::PopStyleColor();

		const float paddingX = style.FramePadding.x;
		ImVec2 size = ImGui::CalcTextSize(text.data());
		if (helpMessage.size())
		{
			ImGui::SameLine();
			UI::HelpMarker(helpMessage);
			size.x += ImGui::CalcTextSize(s_HelpMarker).x + paddingX;
		}

		ImGui::SameLine();
		ImGui::SetCursorPosX(0.0f);
		const ImVec2 pos = ImGui::GetCursorScreenPos();
		const ImVec2 start = ImVec2(size.x + (window->DC.TreeDepth * style.IndentSpacing) + (paddingX * 4.0f), size.y * 0.5f) + pos;
		const ImVec2 end = pos + ImVec2(ImGui::GetWindowWidth() - paddingX - window->ScrollbarSizes.x, size.y * 0.5f);
		window->DrawList->AddLine(start, end, ImGui::GetColorU32(ImGuiCol_Separator), thickness);

		ImGui::Dummy(ImVec2(0.0f, size.y));

		ImGui::Columns(columns);
	}

	void PushItemDisabled()
	{
		// If already disabled, don't make it more dimmer
		const bool bDisabled = (GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) == ImGuiItemFlags_Disabled;

		ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (bDisabled ? 1.f : 0.5f));
	}

	void PopItemDisabled()
	{
		ImGui::PopStyleVar();
		ImGui::PopItemFlag();
	}

	void PushFrameBGColor(const glm::vec4& color)
	{
		ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(color.r, color.g, color.b, color.a));
	}

	void PopFrameBGColor()
	{
		ImGui::PopStyleColor();
	}

	void PushButtonSelectedStyleColors()
	{
		const float coef = 1.5f;
		const auto& colors = ImGui::GetStyle().Colors;
		ImVec4 button = colors[ImGuiCol_Button];
		button.x *= coef; button.y *= coef; button.z *= coef;

		ImVec4 buttonHovered = colors[ImGuiCol_ButtonHovered];
		buttonHovered.x *= coef; buttonHovered.y *= coef; buttonHovered.z *= coef;

		ImVec4 buttonActive = colors[ImGuiCol_ButtonActive];
		buttonActive.x *= coef; buttonActive.y *= coef; buttonActive.z *= coef;

		ImGui::PushStyleColor(ImGuiCol_Button, button);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, buttonHovered);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonActive);
	}

	void PopButtonSelectedStyleColors()
	{
		ImGui::PopStyleColor(3);
	}

	void HelpMarker(const std::string_view text)
	{
		// We don't want help marker to be disabled so we check the current state.
		// If the current state is disabled, we enable it and later restore the state
		size_t disabledCount = 0;
		while ((GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) == ImGuiItemFlags_Disabled)
		{
			disabledCount++;
			UI::PopItemDisabled();
		}

		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.f);
		ImGui::TextDisabled(s_HelpMarker);
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
			ImGui::TextUnformatted(text.data());
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
		ImGui::PopStyleVar();

		// Restore
		for (size_t i = 0; i < disabledCount; ++i)
			UI::PushItemDisabled();
	}

	bool OpenModalPopup(std::string_view name)
	{
		if (ImGui::IsPopupOpen(name.data()))
			return true;

		// Another modal popup that's shown, at this popup's level or above it. The popups below it are the ones being submitted right now
		// (this popup is opened from inside them, as their child), so they don't count.
		// One that wasn't submitted last frame isn't waited for, since it might never be closed
		const ImGuiContext& g = *GImGui;
		for (int i = g.BeginPopupStack.Size; i < g.OpenPopupStack.Size; ++i)
		{
			const ImGuiWindow* popup = g.OpenPopupStack[i].Window;
			if (popup && (popup->Flags & ImGuiWindowFlags_Modal) && (popup->Active || popup->WasActive))
				return false;
		}

		ImGui::OpenPopup(name.data());
		return true;
	}

	ButtonType ShowMessage(const std::string_view title, const std::string_view message, ButtonType buttons)
	{
		if (!OpenModalPopup(title))
			return ButtonType::None;

		ButtonType pressedButton = ButtonType::None;

		// Always center this window when appearing
		ImVec2 center = ImGui::GetMainViewport()->GetCenter();
		ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

		if (ImGui::BeginPopupModal(title.data(), NULL, ImGuiWindowFlags_AlwaysAutoResize))
		{
			ImGui::Text(message.data());
			ImGui::Separator();

			pressedButton = DrawButtons(buttons);

			ImGui::EndPopup();
		}

		return pressedButton;
	}
	
	ButtonType InputPopup(const std::string_view title, const std::string_view hint, std::string& input)
	{
		if (!OpenModalPopup(title))
			return ButtonType::None;

		ButtonType buttons = ButtonType::OKCancel;
		ButtonType pressedButton = ButtonType::None;

		// Always center this window when appearing
		ImVec2 center = ImGui::GetMainViewport()->GetCenter();
		ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

		if (ImGui::BeginPopupModal(title.data(), NULL, ImGuiWindowFlags_AlwaysAutoResize))
		{
			// Set focus on input text
			if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::IsAnyItemActive() && !ImGui::IsMouseClicked(0))
				ImGui::SetKeyboardFocusHere(0);

			if (ImGui::InputTextWithHint("##MyInputPopup", hint.data(), input.data(), input.length() + 1, ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue, UI::TextResizeCallback, &input))
			{
				if (!input.empty())
					pressedButton = ButtonType::OK;
			}

			ImGui::Separator();

			//Manually drawing OK because it needs to be disabled if input is empty.
			if (HasFlags(buttons, ButtonType::OK))
			{
				const bool bDisable = input.size() == 0;
				if (bDisable)
					UI::PushItemDisabled();
				if (ImGui::Button("OK", ImVec2(120, 0)))
				{
					pressedButton = ButtonType::OK;
					ImGui::CloseCurrentPopup();
				}
				if (bDisable)
					UI::PopItemDisabled();
				ImGui::SetItemDefaultFocus();
				ImGui::SameLine();
				buttons = ButtonType(buttons & (~ButtonType::OK)); //Removing OK from mask to draw buttons as usual without OK cuz we already drew it
			}
			if (auto pressed = DrawButtons(buttons); pressed != ButtonType::None)
				pressedButton = pressed;
			
			ImGui::EndPopup();
		}

		return pressedButton;
	}

	void Image(const Ref<Eagle::Image>& image, const ImVec2& size, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& tint_col, const ImVec4& border_col)
	{
		if (!image)
			return;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			VkSampler vkSampler = (VkSampler)Sampler::BilinearSampler->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle();

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGui::Image(textureID, size, uv0, uv1, tint_col, border_col);
		}
	}

	void Image(const Ref<Texture2D>& texture, const ImVec2& size, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& tint_col, const ImVec4& border_col)
	{
		if (!texture || !texture->IsLoaded())
			return;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			const Ref<Eagle::Image>& image = texture->GetImage();
			if (!image)
				return;

			VkSampler vkSampler = (VkSampler)texture->GetSampler()->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle();

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGui::Image(textureID, size, uv0, uv1, tint_col, border_col);
		}
	}

	void ImageMip(const Ref<Texture2D>& texture, uint32_t mip, const ImVec2& size, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& tint_col, const ImVec4& border_col)
	{
		if (!texture || !texture->IsLoaded())
			return;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			const Ref<Eagle::Image>& image = texture->GetImage();
			if (!image)
				return;

			ImageView imageView{ mip };
			VkSampler vkSampler = (VkSampler)texture->GetSampler()->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle(imageView);

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGui::Image(textureID, size, uv0, uv1, tint_col, border_col);
		}
	}

	void ImageMip(const Ref<Eagle::Image>& image, uint32_t mip, const ImVec2& size, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& tint_col, const ImVec4& border_col)
	{
		if (!image)
			return;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			ImageView imageView{ mip };

			VkSampler vkSampler = (VkSampler)Sampler::BilinearSampler->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle(imageView);

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGui::Image(textureID, size, uv0, uv1, tint_col, border_col);
		}
	}

	bool ImageButton(const Ref<Eagle::Image>& image, const ImVec2& size, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& bg_col, const ImVec4& tint_col)
	{
		if (!image)
			return false;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			VkSampler vkSampler = (VkSampler)Sampler::BilinearSampler->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle();

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGuiID id = (ImGuiID)((((uint64_t)vkImageView) >> 32) ^ (uint64_t)vkImageView);

			return ImGui::ImageButtonEx(id, textureID, size, uv0, uv1, bg_col, tint_col);
		}
		return false;
	}

	bool ImageButton(const Ref<Texture2D>& texture, const ImVec2& size, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& bg_col, const ImVec4& tint_col)
	{
		if (!texture || !texture->IsLoaded())
			return false;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			const Ref<Eagle::Image>& image = texture->GetImage();
			if (!image)
				return false;

			VkSampler vkSampler = (VkSampler)texture->GetSampler()->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle();

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGuiID id = (ImGuiID)texture->GetGUID().GetHash();
			return ImGui::ImageButtonEx(id, textureID, size, uv0, uv1, bg_col, tint_col);
		}
		return false;
	}

	bool ImageButtonRotated(const Ref<Texture2D>& texture, const ImVec2& size, float angleRad, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& bg_col, const ImVec4& tint_col)
	{
		if (!texture || !texture->IsLoaded())
			return false;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			const Ref<Eagle::Image>& image = texture->GetImage();
			if (!image)
				return false;

			VkSampler vkSampler = (VkSampler)texture->GetSampler()->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle();

			const ImTextureRef textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGuiID id = (ImGuiID)texture->GetGUID().GetHash();
			return ImGui::ImageButtonRotatedEx(id, textureID.GetTexID(), size, angleRad, uv0, uv1, bg_col, tint_col);
		}
		return false;
	}

	bool ImageButtonRotated(ImGuiID id, ImTextureID textureID, const ImVec2& size, float angleRad, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& bg_col, const ImVec4& tint_col)
	{
		return ImGui::ImageButtonRotatedEx(id, textureID, size, angleRad, uv0, uv1, bg_col, tint_col);
	}

	void AddImage(const Ref<Eagle::Image>& image, const ImVec2& min, const ImVec2& max, const ImVec2& uv0, const ImVec2& uv1, uint32_t col)
	{
		AddImage(image, Sampler::BilinearSampler, min, max, uv0, uv1, col);
	}

	void AddImage(const Ref<Eagle::Image>& image, const Ref<Eagle::Sampler>& sampler, const ImVec2& min, const ImVec2& max, const ImVec2& uv0, const ImVec2& uv1, uint32_t col)
	{
		if (!image)
			return;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			constexpr uint32_t mip = 0;
			ImageView imageView{ mip };
			VkSampler vkSampler = (VkSampler)sampler->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle(imageView);

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGui::GetWindowDrawList()->AddImage(textureID, min, max, uv0, uv1, col);
		}
	}

	void AddImage(const Ref<Texture2D>& texture, const ImVec2& min, const ImVec2& max, const ImVec2& uv0, const ImVec2& uv1, uint32_t col)
	{
		if (!texture || !texture->IsLoaded())
			return;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			const Ref<Eagle::Image>& image = texture->GetImage();
			if (!image)
				return;

			constexpr uint32_t mip = 0;
			ImageView imageView{ mip };
			VkSampler vkSampler = (VkSampler)texture->GetSampler()->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle(imageView);

			const auto textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			ImGui::GetWindowDrawList()->AddImage(textureID, min, max, uv0, uv1, col);
		}
	}

	bool ImageButtonWithText(const Ref<Eagle::Image>& image, const std::string_view text, ImVec2 size, bool bFillFrameDefault, float borderSize, float textHeightOffset, ImVec2 framePadding)
	{
		return ImageButtonWithText(image, Sampler::BilinearSampler, text, size, bFillFrameDefault, borderSize, textHeightOffset, framePadding);
	}

	bool ImageButtonWithText(const Ref<Eagle::Image>& image, const Ref<Eagle::Sampler>& sampler, const std::string_view text, ImVec2 size, bool bFillFrameDefault, float borderSize, float textHeightOffset, ImVec2 framePadding)
	{
		ImGuiContext& g = *GImGui;
		const ImVec2 padding = g.Style.FramePadding;
		const float itemSpacingHeight = g.Style.ItemSpacing.y;

		ImVec2 frameSize = size + framePadding;

		// The displayed text is trimmed to the width of the button, the full name is still used for the ID
		static std::string s_DisplayedText; // Reused between calls to avoid allocating for every single button
		ImVec2 textSize = FitTextToWidth(text, frameSize.x, s_DisplayedText);

		frameSize.y += textSize.y + 2.f * itemSpacingHeight; // 2 item spacings because we add padding at the top and at the bottom

		ImGuiWindow* window = ImGui::GetCurrentWindow();
		const ImRect bb(window->DC.CursorPos, window->DC.CursorPos + frameSize);

		ImVec2 p = ImGui::GetCursorScreenPos();
		const bool bResult = ImGui::InvisibleButton(text.data(), frameSize);

		// Save the data to restore them at the end
		const ImVec2 prevLine = window->DC.CursorPosPrevLine;
		const ImVec2 curLine = window->DC.CursorPos;
		auto buttonItemData = g.LastItemData;

		const bool bHovered = ImGui::IsItemHovered();
		const bool bHeld = bHovered && ImGui::IsMouseDown(ImGuiMouseButton_Left);
		auto& colors = ImGui::GetStyle().Colors;
		if (!bFillFrameDefault)
			ImGui::PushStyleColor(ImGuiCol_Button, colors[ImGuiCol_WindowBg]);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, borderSize);
		
		const ImU32 col = ImGui::GetColorU32((bHeld && bHovered) ? ImGuiCol_ButtonActive : bHovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button);
		ImGui::RenderFrame(bb.Min, bb.Max, col, true, ImClamp((float)ImMin(padding.x, padding.y), 0.0f, g.Style.FrameRounding));
		
		ImGui::PopStyleVar();
		if (!bFillFrameDefault)
			ImGui::PopStyleColor();

		UI::AddImage(image, sampler, p + padding * 0.5f, p + size - padding * 0.5f);

		// Centering text
		ImGui::SetCursorScreenPos(ImVec2(glm::max(p.x, p.x + 0.5f * (size.x - textSize.x)), p.y + size.y + itemSpacingHeight + textHeightOffset));

		ImGui::TextUnformatted(s_DisplayedText.c_str());

		window->DC.CursorPos = curLine;
		window->DC.CursorPosPrevLine = prevLine;
		g.LastItemData = buttonItemData;

		return bResult;
	}

	bool ImageButtonWithText(const Ref<Texture2D>& texture, const std::string_view text, ImVec2 size, bool bFillFrameDefault, float borderSize, float textHeightOffset, ImVec2 framePadding)
	{
		return ImageButtonWithText(texture->GetImage(), text, size, bFillFrameDefault, borderSize, textHeightOffset, framePadding);
	}

	bool ImageButtonWithTextHorizontal(const Ref<Texture2D>& image, const std::string_view text, ImVec2 size, float frameHeight, bool bFillFrameDefault)
	{
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		const float scale = size.x / 50.f;
		const float desiredFontSize = s_Fonts.Regular.BaseSize * scale;

		FontData* bestFont = &s_Fonts.Regular;
		for (uint32_t i = 0; i < FontContext::NumFonts; ++i)
		{
			auto& font = s_Fonts.Fonts[i];
			const float currDiff = glm::abs(font.BaseSize - desiredFontSize);
			const float bestDiff = glm::abs(bestFont->BaseSize - desiredFontSize);
			if (currDiff < bestDiff)
			{
				bestFont = &font;
			}
		}
		ImGui::PushFont(bestFont->Font, desiredFontSize);

		ImGuiContext& g = *GImGui;
		const ImVec2 padding = g.Style.FramePadding;
		const ImVec2 textSize = ImGui::CalcTextSize(text.data(), NULL, true);
		const float itemSpacingWidth = g.Style.ItemSpacing.x;
		const float itemSpacingHeight = g.Style.ItemSpacing.y;

		const float frameWidth = glm::max(1.f, ImGui::GetContentRegionAvail().x);
		ImVec2 frameSize = ImVec2(frameWidth, frameHeight);

		const ImRect bb(window->DC.CursorPos, window->DC.CursorPos + frameSize);

		ImVec2 p = ImGui::GetCursorScreenPos();
		const bool bResult = ImGui::InvisibleButton(text.data(), frameSize);

		// Save the data to restore them at the end
		const ImVec2 prevLine = window->DC.CursorPosPrevLine;
		const ImVec2 curLine = window->DC.CursorPos;
		auto buttonItemData = g.LastItemData;

		const bool bHovered = ImGui::IsItemHovered();
		const bool bHeld = bHovered && ImGui::IsMouseDown(ImGuiMouseButton_Left);
		auto& colors = ImGui::GetStyle().Colors;
		if (!bFillFrameDefault)
			ImGui::PushStyleColor(ImGuiCol_Button, colors[ImGuiCol_WindowBg]);

		const ImU32 col = ImGui::GetColorU32((bHeld && bHovered) ? ImGuiCol_ButtonActive : bHovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button);
		ImGui::RenderFrame(bb.Min, bb.Max, col, true, ImClamp((float)ImMin(padding.x, padding.y), 0.0f, g.Style.FrameRounding));

		if (!bFillFrameDefault)
			ImGui::PopStyleColor();

		const ImVec2 imageEnd = ImVec2(p.x + size.x, p.y + size.y);
		UI::AddImage(image, p, imageEnd);

		// Centering text
		ImGui::SetCursorScreenPos(ImVec2(imageEnd.x + itemSpacingWidth, imageEnd.y - 0.5f * (bb.Max.y - bb.Min.y) - textSize.y * 0.5f));

		ImGui::Text(text.data());

		window->DC.CursorPos = curLine;
		window->DC.CursorPosPrevLine = prevLine;
		g.LastItemData = buttonItemData;

		ImGui::PopFont();

		return bResult;
	}
	
	ImTextureID GetTextureID(const Ref<Texture2D>& texture)
	{
		if (!texture || !texture->IsLoaded())
			return 0;

		if (RendererContext::Current() == RendererAPIType::Vulkan)
		{
			const Ref<Eagle::Image>& image = texture->GetImage();
			if (!image)
				return 0;

			VkSampler vkSampler = (VkSampler)texture->GetSampler()->GetHandle();
			VkImageView vkImageView = (VkImageView)image->GetImageViewHandle();

			const ImTextureRef textureID = ImGui_ImplVulkan_AddTexture(vkSampler, vkImageView, s_VulkanImageLayout, image->GetRevision());
			return textureID.GetTexID();
		}
		return 0;
	}

	bool HasWidgetInput()
	{
		ImGuiContext& g = *GImGui;
		if (g.InputEventsTrail.empty())
			return false;

		// Popups opened by the window are a part of it (for example, the list of a combo)
		const bool bHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
		const bool bFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

		// The events that ImGui processed this frame
		for (const ImGuiInputEvent& event : g.InputEventsTrail)
		{
			switch (event.Type)
			{
			case ImGuiInputEventType_MouseButton:
			case ImGuiInputEventType_MouseWheel:
				if (bHovered)
					return true;
				break;

			case ImGuiInputEventType_Key:
			case ImGuiInputEventType_Text:
				if (bFocused)
					return true;
				break;

			default: // Mouse movement doesn't change values by itself (a drag only does while its widget is active)
				break;
			}
		}
		return false;
	}

	bool IsInteracting()
	{
		// The guizmo doesn't use ImGui items, it's tracked separately
		return ImGui::IsAnyItemActive() || ImGuizmo::IsUsingAny();
	}

	std::string GetEnumDisplayName(std::string_view name)
	{
		constexpr std::string_view exceptions[] = { "AgX" };
		if (std::ranges::contains(exceptions, name))
			return std::string(name);

		return Utils::ToDisplayName(name);
	}
}
