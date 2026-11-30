#pragma once

#include "Eagle/Core/Entity.h"
#include "Eagle/Core/EnumUtils.h"
#include "Eagle/Renderer/VidWrappers/Texture.h"
#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Utils/ThumbnailCache.h"
#include "Eagle/Script/ScriptUtils.h"

#include "imgui.h"
#include "magic_enum.hpp"
#include "magic_enum_utility.hpp"

namespace Eagle
{
	class Asset;
	class Image;
}

class ScriptEnumFields;

namespace Eagle::UI
{
	enum class ButtonType
	{
		None = 0,
		OK = 0b00000001,
		Cancel = 0b00000010,
		OKCancel = 0b00000011,
		Yes = 0b00000100,
		No = 0b00001000,
		YesNo = 0b00001100,
		YesNoCancel = 0b00001110
	};
	DECLARE_FLAGS(ButtonType);

	// Internal usage only
	void UpdateIDBuffer(const std::string_view label);
	const char* GetIDBuffer();

	const Ref<Eagle::Image> GetAssetPreview(const Ref<Asset>& asset);

	// Called when the preview/thumbnail of an asset is clicked in a C# field drawn by `Property(PublicField&, ...)`
	using OpenAssetCallback = std::function<void(const Ref<Asset>&)>;
	void SetOpenAssetCallback(OpenAssetCallback callback);

	// Fonts
	void LoadFonts();
	void PushFontRegular(float overrideFontSize = 0.0f);
	void PushFontHeader(float overrideFontSize = 0.0f);
	void PushFontHeader2(float overrideFontSize = 0.0f); // Bigger than Header
	void PushFontBold(float overrideFontSize = 0.0f);
	void PopFont();

	// @bReturnOnEnter. If set to true, the function won't return true while the values is being changed. True will be returned after a user stops editing the value
	bool DrawVec3Control(const std::string_view label, glm::vec3& values, const glm::vec3& resetValues = glm::vec3{ 0.f }, float columnWidth = 100.f, bool bReturnOnEnter = false);
	bool DrawQuatControl(const std::string_view label, glm::quat& values, const glm::quat& resetValues = glm::quat(1.f, 0.f, 0.f, 0.f), float columnWidth = 100.f, bool bReturnOnEnter = false);

	ButtonType DrawButtons(ButtonType buttons);
	void HelpMarker(const std::string_view text);

	//Grid Name needs to be unique
	void BeginPropertyGrid(const std::string_view gridName);
	void EndPropertyGrid();

	// Limits the width of the value widgets of the property functions. By default, they fill the value column of a property grid.
	// @width. In pixels. 0 means no limit
	void PushPropertyMaxValueWidth(float width);
	void PopPropertyMaxValueWidth();
	float GetPropertyMaxValueWidth(); // 0 if there's no limit

	// Pushes the item width that fills the rest of the value column, but at most `GetPropertyMaxValueWidth()`.
	void PushPropertyValueWidth();
	void PopPropertyValueWidth();

	bool Property(const std::string_view label, bool& value, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool Property(const std::string_view label, const std::vector<std::string>& customLabels, bool* values, const std::string_view helpMessage = "");
	bool PropertyText(const std::string_view label, std::string& value, const std::string_view helpMessage = "", ImGuiInputTextFlags flags = 0, const std::function<void()>& customLabelCallback = {});
	bool PropertyTextMultiline(const std::string_view label, std::string& value, const std::string_view helpMessage = "");
	bool PropertyText(const std::string_view label, std::vector<std::string>& values, const std::string_view helpMessage = "");
	// @instance. Can be nullptr if `bRuntime` is false
	// @entity. If entity is not provided, Entity field types won't be processed
	bool Property(PublicField& field, MonoObject* instance = nullptr, bool bRuntime = false, Entity entity = Entity::Null);

	bool Text(const std::string_view label, const std::string_view text, const std::string_view helpMessage = "");
	bool TextLink(const std::string_view text, const std::string_view url);
	bool BulletLink(const std::string_view text, const std::string_view url);

	bool PropertyDrag(const std::string_view label, int32_t& value, float speed = 1.f, int min = 0, int max = 0, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool PropertyDrag(const std::string_view label, glm::ivec2& value, float speed = 1.f, int min = 0, int max = 0, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool PropertyDrag(const std::string_view label, uint32_t& value, float speed = 1.f, int min = 0, int max = 0, const std::string_view helpMessage = "");
	bool PropertyDrag(const std::string_view label, glm::uvec2& value, float speed = 1.f, int min = 0, int max = 0, const std::string_view helpMessage = "");
	bool PropertyDrag(const std::string_view label, float& value, float speed = 1.f, float min = 0.f, float max = 0.f, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool PropertyDrag(const std::string_view label, glm::vec2& value, float speed = 1.f, float min = 0.f, float max = 0.f, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool PropertyDrag(const std::string_view label, glm::vec3& value, float speed = 1.f, float min = 0.f, float max = 0.f, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool PropertyDrag(const std::string_view label, glm::vec4& value, float speed = 1.f, float min = 0.f, float max = 0.f, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool PropertyDrag(const std::string_view label, glm::ivec3& value, float speed = 1.f, int min = 0, int max = 0, const std::string_view helpMessage = "");
	bool PropertyDrag(const std::string_view label, glm::uvec3& value, float speed = 1.f, int min = 0, int max = 0, const std::string_view helpMessage = "");

	// Can be used to draw custom widgets for editing the value. The callback must return a bool to indicate whether the value was changed or not
	// Callback receives an ID hash-string that can be used for a widget to uniquly identify it.
	// You can't use it for multiple widgets, otherwise there'll be ID collisions. Call `UpdateIDBuffer` to update it and then you can reuse it
	bool PropertyCustom(const std::string_view label, const std::function<bool(const char*)>& callback, const std::string_view helpMessage = "");

	bool PropertySlider(const std::string_view label, int& value, int min, int max, const std::string_view helpMessage = "");
	bool PropertySlider(const std::string_view label, uint32_t& value, int min, int max, const std::string_view helpMessage = "");
	bool PropertySlider(const std::string_view label, float& value, float min, float max, const std::string_view helpMessage = "");
	bool PropertySlider(const std::string_view label, glm::vec2& value, float min, float max, const std::string_view helpMessage = "");
	bool PropertySlider(const std::string_view label, glm::vec3& value, float min, float max, const std::string_view helpMessage = "");
	bool PropertySlider(const std::string_view label, glm::vec4& value, float min, float max, const std::string_view helpMessage = "");

	bool PropertyColor(const std::string_view label, glm::vec3& value, bool bHDR = false, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool PropertyColor(const std::string_view label, glm::vec4& value, bool bHDR = false, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});

	bool PropertyBitMask(const std::string_view label, uint32_t& value, const std::vector<std::pair<std::string, uint32_t>>& masks, const std::string_view helpMessage = "");

	bool InputFloat(const std::string_view label, float& value, float step = 0.f, float stepFast = 0.f, const std::string_view helpMessage = "");
	bool InputDouble(const std::string_view label, double& value, double step = 0.f, double stepFast = 0.f, const std::string_view helpMessage = "");
	bool InputText(const std::string_view label, std::string& value, ImGuiInputTextFlags flags = ImGuiInputTextFlags_None, const std::string_view helpMessage = "");
	bool InputTextWithHint(const std::string_view label, std::string& value, std::string_view hint, ImGuiInputTextFlags flags = ImGuiInputTextFlags_None, const std::string_view helpMessage = "");
	bool InputTextMultiline(const std::string_view label, std::string& value, ImGuiInputTextFlags flags = ImGuiInputTextFlags_None, const std::string_view helpMessage = "");

	// @uniqueID If non zero, it will be used as an ID from ImGui
	bool PushTreeNode(const std::string_view label, bool bOpenedByDefault = false, bool bFramed = true, const std::string_view helpMessage = "", uint64_t uniqueID = 0);
	void PopTreeNode();
	
	// Returns true if selection changed.
	// outSelectedIndex - index of the selected option
	// ComboWithNone adds a 'None' option as first. outSelectedIndex is -1 if None is selected
	// OptionsSize can be smaller to cutoff some options
	bool Combo(const std::string_view label, uint32_t currentSelection, const std::vector<std::string>& options, int& outSelectedIndex, const std::vector<std::string>& tooltips = {}, const std::string_view helpMessage = "");
	bool Combo(const std::string_view label, uint32_t currentSelection, const std::vector<std::string>& options, size_t optionsSize, int& outSelectedIndex, const std::vector<std::string>& tooltips = {}, const std::string_view helpMessage = "");
	bool ComboWithNone(const std::string_view label, int currentSelectionIndex, const std::vector<std::string>& options, int& outSelectedIndex, const std::vector<std::string>& tooltips = {}, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});
	bool ComboWithNone(const std::string_view label, std::string& moduleName, const std::map<std::string, EntityScriptClass>& entityClasses);
	bool Combo(const std::string_view label, int currentValue, const ScriptEnumFields& fields, int& outSelectedValue, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});

	// An ID that isn't a type of the project is shown as unknown, and it's kept until another type is picked.
	// @bAllowAuto. Adds "Auto" (`AINavigation::AutoAgentTypeID`) as the first option.
	// @getDisabledReason. Optional. An option is grayed out and can't be picked if it returns a reason, which is shown in its tooltip
	// Returns true if it was changed.
	bool NavAgentTypeCombo(const std::string_view label, uint32_t& agentTypeID, bool bAllowAuto, const std::string_view helpMessage = "",
		const std::function<std::string(uint32_t)>& getDisabledReason = {}, const std::function<void()>& customLabelCallback = {});

	bool NavAreaCombo(const std::string_view label, uint32_t& areaID, const std::string_view helpMessage = "", const std::function<void()>& customLabelCallback = {});

	// How an enum value is shown: its name split into words, e.g. "MatchWidthOrHeight" -> "Match Width Or Height"
	std::string GetEnumDisplayName(std::string_view name);

	template <typename Enum> requires std::is_enum_v<Enum>
	const std::string& GetEnumDisplayName(Enum value)
	{
		static const auto names = []
		{
			constexpr auto& enumNames = magic_enum::enum_names<Enum>();
			std::array<std::string, enumNames.size()> result;
			for (size_t i = 0; i < enumNames.size(); ++i)
				result[i] = GetEnumDisplayName(enumNames[i]);
			return result;
		}();

		static const std::string s_Unknown;
		const auto index = magic_enum::enum_index(value);
		return index ? names[*index] : s_Unknown;
	}

	template <typename Enum>
	bool ComboEnum(const std::string_view label, Enum& current, const std::string_view helpMessage = "")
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

		if (ImGui::BeginCombo(GetIDBuffer(), GetEnumDisplayName(current).c_str()))
		{
			constexpr auto& entries = magic_enum::enum_entries<Enum>();
			for (size_t i = 0; i < entries.size(); ++i)
			{
				const auto& entry = entries[i];
				bool isSelected = (current == entry.first);

				if (ImGui::Selectable(GetEnumDisplayName(entry.first).c_str(), isSelected))
				{
					bModified = true;
					current = entry.first;
				}

				if (isSelected)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}

		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	template <typename Enum>
	bool RadioButtonsEnum(const std::string_view label, Enum& current, const std::string_view helpMessage = "")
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
		ImGui::PushID(GetIDBuffer());

		constexpr auto& entries = magic_enum::enum_entries<Enum>();
		constexpr size_t numEntries = entries.size();
		int currentInt = int(current);
		for (size_t i = 0; i < numEntries; ++i)
		{
			const auto& entry = entries[i];

			if (ImGui::RadioButton(GetEnumDisplayName(entry.first).c_str(), &currentInt, int(entry.first)))
			{
				current = (Enum)currentInt;
				bModified = true;
			}

			if (i != (numEntries - 1))
				ImGui::SameLine();
		}

		ImGui::PopID();
		PopPropertyValueWidth();
		ImGui::NextColumn();
		return bModified;
	}

	bool Button(const std::string_view label, const std::string_view buttonText, const ImVec2& size = ImVec2(0, 0));

	void Tooltip(const std::string_view tooltip);

	void TextWithSeparator(const std::string_view text, float thickness = 2.5f, const std::string_view helpMessage = "");

	void PushItemDisabled();
	void PopItemDisabled();

	void PushFrameBGColor(const glm::vec4& color);
	void PopFrameBGColor();

	void PushButtonSelectedStyleColors();
	void PopButtonSelectedStyleColors();

	// For a modal popup that's opened every frame while it should be shown, call this instead of `ImGui::OpenPopup`.
	// It opens the popup unless another modal popup is open, then this one waits until that one closes. Returns whether the popup is open.
	bool OpenModalPopup(std::string_view name);

	ButtonType ShowMessage(const std::string_view title, const std::string_view message, ButtonType buttons);
	ButtonType InputPopup(const std::string_view title, const std::string_view hint, std::string& input);

	void Image(const Ref<Eagle::Image>& image, const ImVec2& size, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& tint_col = ImVec4(1, 1, 1, 1), const ImVec4& border_col = ImVec4(0, 0, 0, 0));
	void ImageMip(const Ref<Eagle::Image>& image, uint32_t mip, const ImVec2& size, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& tint_col = ImVec4(1, 1, 1, 1), const ImVec4& border_col = ImVec4(0, 0, 0, 0));
	void Image(const Ref<Texture2D>& texture, const ImVec2& size, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& tint_col = ImVec4(1, 1, 1, 1), const ImVec4& border_col = ImVec4(0, 0, 0, 0));
	void ImageMip(const Ref<Texture2D>& texture, uint32_t mip, const ImVec2& size, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& tint_col = ImVec4(1, 1, 1, 1), const ImVec4& border_col = ImVec4(0, 0, 0, 0));
	bool ImageButton(const Ref<Eagle::Image>& image, const ImVec2& size, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& bg_col = ImVec4(0, 0, 0, 0), const ImVec4& tint_col = ImVec4(1, 1, 1, 1));
	bool ImageButton(const Ref<Texture2D>& texture, const ImVec2& size, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& bg_col = ImVec4(0, 0, 0, 0), const ImVec4& tint_col = ImVec4(1, 1, 1, 1));
	bool ImageButtonRotated(const Ref<Texture2D>& texture, const ImVec2& size, float angleRad, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& bg_col = ImVec4(0, 0, 0, 0), const ImVec4& tint_col = ImVec4(1, 1, 1, 1));
	bool ImageButtonRotated(ImGuiID id, ImTextureID textureID, const ImVec2& size, float angleRad, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), const ImVec4& bg_col = ImVec4(0, 0, 0, 0), const ImVec4& tint_col = ImVec4(1, 1, 1, 1));
	void AddImage(const Ref<Eagle::Image>& image, const ImVec2& min, const ImVec2& max, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), uint32_t col = IM_COL32_WHITE);
	void AddImage(const Ref<Eagle::Image>& image, const Ref<Eagle::Sampler>& sampler, const ImVec2& min, const ImVec2& max, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), uint32_t col = IM_COL32_WHITE);
	void AddImage(const Ref<Texture2D>& texture, const ImVec2& min, const ImVec2& max, const ImVec2& uv0 = ImVec2(0, 0), const ImVec2& uv1 = ImVec2(1, 1), uint32_t col = IM_COL32_WHITE);
	bool ImageButtonWithText(const Ref<Eagle::Image>& image, const std::string_view text, ImVec2 size, bool bFillFrameDefault = true, float borderSize = 1.f, float textHeightOffset = 0.f, ImVec2 framePadding = ImVec2{ 0, 0 });
	bool ImageButtonWithText(const Ref<Eagle::Image>& image, const Ref<Eagle::Sampler>& sampler, const std::string_view text, ImVec2 size, bool bFillFrameDefault = true, float borderSize = 1.f, float textHeightOffset = 0.f, ImVec2 framePadding = ImVec2{ 0, 0 });
	bool ImageButtonWithText(const Ref<Texture2D>& texture, const std::string_view text, ImVec2 size, bool bFillFrameDefault = true, float borderSize = 1.f, float textHeightOffset = 0.f, ImVec2 framePadding = ImVec2{ 0, 0 });
	bool ImageButtonWithTextHorizontal(const Ref<Texture2D>& image, const std::string_view text, ImVec2 size, float frameHeight, bool bFillFrameDefault = true);
	ImTextureID GetTextureID(const Ref<Texture2D>& texture);

	int TextResizeCallback(ImGuiInputTextCallbackData* data);

	// maxItemWidth. Ignored if < 0
	template<class Type>
	bool DrawAssetSelection(const std::string_view label, Ref<Type>& modifyingAsset, const std::string_view helpMessage = "", float maxItemWidth = -1.f, const Ref<Eagle::Image>& preview = nullptr, bool* outPreviewClicked = nullptr, const std::function<void()>& customLabelCallback = {})
	{
		const ImVec2 previewSize = ImVec2(32.f, 32.f);
		bool bResult = false;
		constexpr bool bRenderablePreview = std::is_same<Type, AssetBaseMesh>::value ? true : ThumbnailCache::IsRenderableAssetType(Type::GetAssetType_Static());

		auto HandleDropEvent = [&bResult, &modifyingAsset]()
		{
			if (ImGui::BeginDragDropTarget())
			{
				auto processAssetDrop = [&](AssetType assetType)
				{
					if (assetType == AssetType::None)
						return;

					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GetAssetDragDropCellTag(assetType)))
					{
						const wchar_t* payload_n = (const wchar_t*)payload->Data;
						Path filepath = Path(payload_n);
						Ref<Asset> asset;
						if (AssetManager::Get(filepath, &asset) == false)
						{
							asset = Asset::Create(filepath);
							AssetManager::Register(asset);
						}
						bResult = asset != modifyingAsset;
						if (bResult)
							modifyingAsset = Cast<Type>(asset);
					}
				};

				if constexpr (std::is_same<Type, Asset>::value)
				{
					magic_enum::enum_for_each<AssetType>([&](auto val)
					{
						processAssetDrop(val);
					});
				}
				else if constexpr (std::is_same<Type, AssetBaseMesh>::value)
				{
					processAssetDrop(AssetType::StaticMesh);
					processAssetDrop(AssetType::SkeletalMesh);
				}
				else
				{
					processAssetDrop(Type::GetAssetType_Static());
				}

				ImGui::EndDragDropTarget();
			}
		};

		if constexpr (std::is_same<Type, AssetTexture2D>::value || std::is_same<Type, AssetTextureCube>::value)
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + previewSize.y * 0.5f - ImGui::CalcTextSize(label.data()).y * 0.5f); // Place text in the middle
		else if (preview)
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + previewSize.y * 0.5f - ImGui::CalcTextSize(label.data()).y * 0.5f);
		else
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

		const std::string assetName = modifyingAsset ? Utils::AsString(modifyingAsset->GetPath().stem()) : "None";
		const int noneOffset = 1; // It's required to correctly set what item is selected, since the first one is alwasy `None`, we need to offset it
		ImGui::PushID(label.data());

		if constexpr (std::is_same<Type, AssetTexture2D>::value)
		{
			if (modifyingAsset || Texture2D::NoneIconTexture)
			{
				const ImVec2 p = ImGui::GetCursorScreenPos();
				const bool bClicked = ImGui::InvisibleButton("##preview_inv_btn", previewSize);
				const bool bHovered = ImGui::IsItemHovered();
				ImGui::SetCursorScreenPos(p);

				UI::Image(modifyingAsset ? modifyingAsset->GetTexture() : Texture2D::NoneIconTexture, previewSize, { 0, 0 }, { 1, 1 }, bHovered && modifyingAsset ? ImVec4(0.5f, 0.5f, 0.5f, 1.f) : ImVec4(1.f, 1.f, 1.f, 1.f));
				HandleDropEvent();

				if (outPreviewClicked)
				{
					*outPreviewClicked = bClicked;
				}

				ImGui::SameLine();
			}
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		}
		else if constexpr (std::is_same<Type, AssetTextureCube>::value)
		{
			if ((modifyingAsset && modifyingAsset->GetTexture()->GetTexture2D()) || Texture2D::NoneIconTexture)
			{
				const ImVec2 p = ImGui::GetCursorScreenPos();
				const bool bClicked = ImGui::InvisibleButton("##preview_inv_btn", previewSize);
				const bool bHovered = ImGui::IsItemHovered();
				ImGui::SetCursorScreenPos(p);

				UI::Image(modifyingAsset ? modifyingAsset->GetTexture()->GetTexture2D() : Texture2D::NoneIconTexture, previewSize, { 0, 0 }, { 1, 1 }, bHovered && modifyingAsset ? ImVec4(0.5f, 0.5f, 0.5f, 1.f) : ImVec4(1.f, 1.f, 1.f, 1.f));
				HandleDropEvent();

				if (outPreviewClicked)
				{
					*outPreviewClicked = bClicked;
				}

				ImGui::SameLine();
			}
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		}
		else
		{
			if (preview)
			{
				const ImVec2 p = ImGui::GetCursorScreenPos();
				const bool bClicked = ImGui::InvisibleButton("##preview_inv_btn", previewSize);
				const bool bHovered = ImGui::IsItemHovered();
				ImGui::SetCursorScreenPos(p);

				UI::Image(preview, previewSize, { 0, 0 }, { 1, 1 }, bHovered && modifyingAsset ? ImVec4(0.5f, 0.5f, 0.5f, 1.f) : ImVec4(1.f, 1.f, 1.f, 1.f));
				HandleDropEvent();

				if (outPreviewClicked)
				{
					*outPreviewClicked = bClicked;
				}
				ImGui::SameLine();
				ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
			}
		}

		const bool bApplyMaxWidth = maxItemWidth > 0.f;
		if (bApplyMaxWidth)
			ImGui::PushItemWidth(glm::min(maxItemWidth, ImGui::GetContentRegionAvail().x));

		static std::string search;
		const bool bBeginCombo = ImGui::BeginCombo("##", assetName.c_str(), ImGuiComboFlags_HeightLarge);
		const bool bJustOpened = ImGui::IsWindowAppearing();

		if (modifyingAsset)
		{
			UI::Tooltip(assetName);
		}

		HandleDropEvent();

		if (bBeginCombo)
		{
			const int nonePosition = 0;
			int currentItemIdx = nonePosition;
			// Initially find currently selected asset to scroll to it.
			if (modifyingAsset)
			{
				uint32_t i = noneOffset;
				const auto& allAssets = AssetManager::GetAssets();
				for (const auto& [unused, asset] : allAssets)
				{
					if (asset == modifyingAsset)
					{
						currentItemIdx = i;
						break;
					}
					if (const auto& castedAsset = Cast<Type>(asset))
						i++;
				}
			}

			if (bJustOpened)
			{
				search.clear();
				ImGui::SetKeyboardFocusHere();
			}
			UI::InputTextWithHint("##search", search, "Search");
			ImGui::Separator();

			const float listHeight = ImGui::GetTextLineHeightWithSpacing() * 8.0f;
			ImGui::BeginChild("##scrollable", ImVec2(0, listHeight));

			// Draw none
			{
				const bool bSelected = (currentItemIdx == nonePosition);
				if (ImGui::Selectable("None", bSelected))
					currentItemIdx = nonePosition;

				// Set the initial focus when opening the combo (scrolling + keyboard navigation focus)
				if (bSelected)
					ImGui::SetItemDefaultFocus();

				if (ImGui::IsItemClicked())
				{
					currentItemIdx = nonePosition;
					modifyingAsset.reset();
					bResult = true;
					ImGui::CloseCurrentPopup();
				}
			}

			// Drawing all existing asset
			const auto& allAssets = AssetManager::GetAssets();
			uint32_t i = noneOffset;
			for (const auto& [path, asset] : allAssets)
			{
				const auto castedAsset = Cast<Type>(asset);
				if (!castedAsset)
					continue;

				if (!search.empty())
				{
					const std::string filename = Utils::AsString(path.stem());
					std::size_t pos = Utils::FindSubstringI(filename, search);
					if (pos == std::string::npos)
					{
						continue;
					}
				}

				const bool bSelected = currentItemIdx == i;
				ImGui::PushID((void*)asset->GetGUID().GetHash());

				bool bSelectableTriggered = ImGui::Selectable("##label", bSelected, ImGuiSelectableFlags_AllowOverlap, { 0.0f, previewSize.y });
				bSelectableTriggered |= ImGui::IsItemClicked();
				if (bJustOpened && bSelected)
				{
					ImGui::SetScrollHereY();
				}

				bool bHasPreview = false;
				if constexpr (std::is_same<Type, Asset>::value)
				{
					if (const auto texture2DAsset = Cast<AssetTexture2D>(asset))
					{
						ImGui::SameLine();
						UI::Image(texture2DAsset->GetTexture(), previewSize);
						bHasPreview = true;
					}
					else if (const auto textureCubeAsset = Cast<AssetTextureCube>(asset))
					{
						if (const auto& texture2D = textureCubeAsset->GetTexture()->GetTexture2D())
						{
							ImGui::SameLine();
							UI::Image(texture2D, previewSize);
							bHasPreview = true;
						}
					}
					else if (bRenderablePreview)
					{
						ImGui::SameLine();
						Ref<Eagle::Image> preview = ThumbnailCache::Get(asset);
						UI::Image(preview ? preview : Texture2D::NoneIconTexture->GetImage(), previewSize);
						bHasPreview = true;
					}
				}
				else if constexpr (std::is_same<Type, AssetTexture2D>::value)
				{
					ImGui::SameLine();
					UI::Image(castedAsset->GetTexture(), previewSize);
					bHasPreview = true;
				}
				else if constexpr (std::is_same<Type, AssetTextureCube>::value)
				{
					if (const auto& texture2D = castedAsset->GetTexture()->GetTexture2D())
					{
						ImGui::SameLine();
						UI::Image(texture2D, previewSize);
						bHasPreview = true;
					}
				}
				else if constexpr (bRenderablePreview)
				{
					ImGui::SameLine();
					Ref<Eagle::Image> preview = ThumbnailCache::Get(asset);
					UI::Image(preview ? preview : Texture2D::NoneIconTexture->GetImage(), previewSize);
					bHasPreview = true;
				}

				ImGui::SameLine();
				if (bHasPreview)
					ImGui::SetCursorPosY(ImGui::GetCursorPosY() + previewSize.y * 0.25f);
				ImGui::Text("%s", Utils::AsString(path.stem()).c_str());

				// Set the initial focus when opening the combo (scrolling + keyboard navigation focus)
				if (bSelected)
					ImGui::SetItemDefaultFocus();

				if (bSelectableTriggered)
				{
					currentItemIdx = i;

					modifyingAsset = castedAsset;
					bResult = true;
					ImGui::CloseCurrentPopup();
				}
				++i;
				ImGui::PopID();
			}
			
			ImGui::EndChild();
			ImGui::EndCombo();
		}

		if (bApplyMaxWidth)
			ImGui::PopItemWidth();

		PopPropertyValueWidth();
		ImGui::NextColumn();
		ImGui::PopID();

		return bResult;
	}

	template<class Type>
	bool DrawAssetSelection(const std::string_view label, Ref<Type>& modifyingAsset, const Ref<Eagle::Image>& preview, bool* outPreviewClicked = nullptr)
	{
		return DrawAssetSelection(label, modifyingAsset, "", -1.f, preview, outPreviewClicked);
	}

	// Whether the current ImGui window (including its child windows and popups) received input this frame
	// that a widget could react to: a mouse button or wheel while it's hovered, or a key or text while it's focused.
	// Widgets only change values in response to input (or while they're active), so a frame without it can't start an edit
	bool HasWidgetInput();

	// Whether the user is interacting with a widget (for example, dragging a value, typing, or dragging the guizmo)
	bool IsInteracting();
}
