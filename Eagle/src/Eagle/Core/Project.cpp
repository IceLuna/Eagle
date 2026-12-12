#include "egpch.h"
#include "Project.h"
#include "Application.h"

#include "Eagle/Core/Scene.h"
#include "Eagle/Core/Serializer.h"
#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/Shader.h"
#include "Eagle/Utils/PlatformUtils.h"
#include "Eagle/Utils/YamlUtils.h"
#include "Eagle/Utils/Compressor.h"
#include "Eagle/Utils/SerializerUtils.h"
#include "Eagle/Core/AsyncTask.h"

#include <magic_enum_utility.hpp>
#include <glm/gtc/integer.hpp>

namespace Eagle
{
	constexpr uint32_t s_MaxCollisionGroups = sizeof(uint32_t) * 8;
	static bool s_bGameBuildInProgress = false; // Main thread only

	ProjectInfo Project::s_Info = {};

	static void OnCollisionGroupsChanged(const ProjectInfo& info)
	{
		AssetEntity::InvalidateCollisionGroups(info.AllCollisionGroupsMask);

		// Invalidate skeletal meshes (ragdolls)
		const auto& assets = AssetManager::GetAssets();
		for (const auto& [_, asset] : assets)
		{
			if (asset->GetAssetType() != AssetType::SkeletalMesh)
				continue;

			auto skeletalAsset = Cast<AssetSkeletalMesh>(asset);
			const auto& mesh = skeletalAsset->GetMesh();

			const uint32_t collisionGroup = uint32_t(mesh->GetCollisionGroup()) & info.AllCollisionGroupsMask;
			const uint32_t interactingCollisionGroup = uint32_t(mesh->GetInteractingCollisionGroup()) & info.AllCollisionGroupsMask;

			mesh->SetCollisionGroup(CollisionGroup(collisionGroup));
			mesh->SetInteractingCollisionGroup(CollisionGroup(interactingCollisionGroup));
			mesh->RegenerateRagdollData(mesh->GetRagdollSettings());
		}
	}

	static void LoadCollisionGroups(const YAML::Node& groupsNode, ProjectInfo& info)
	{
		info.UserCollisionGroups.clear();
		info.AllCollisionGroups.clear();
		info.AllCollisionGroupsMask = 0u;
		info.CollisionGroupGUIDs.clear();

		info.CollisionGroupGUIDs.reserve(s_MaxCollisionGroups);
		info.AllCollisionGroups.reserve(s_MaxCollisionGroups);
		magic_enum::enum_for_each<CollisionGroup>([&info](CollisionGroup group)
		{
			uint32_t mask = uint32_t(group);
			info.AllCollisionGroups.push_back(std::make_pair(Utils::GetEnumName(group), mask));
			const size_t index = info.CollisionGroupGUIDs.size() + 1;
			info.CollisionGroupGUIDs.emplace_back(index);

			EG_CORE_ASSERT((info.AllCollisionGroupsMask & mask) == 0);
			info.AllCollisionGroupsMask |= mask;
		});
		info.CollisionGroupGUIDs.resize(s_MaxCollisionGroups, GUID64(0));

		if (!groupsNode)
			return;

		info.UserCollisionGroups.reserve(groupsNode.size());
		for (const auto& groupNode : groupsNode)
		{
			CollisionGroupInfo group;
			group.first = groupNode["Name"].as<std::string>();
			group.second = groupNode["Mask"].as<uint32_t>();
			GUID64 guid = groupNode["GUID"].as<GUID64>();
			Project::AddUserCollisionGroup(group, guid);
		}
		OnCollisionGroupsChanged(info);
	}

	static GUID64 GetCollisionGroupGUID(const ProjectInfo& info, uint32_t mask)
	{
		if ((info.AllCollisionGroupsMask & mask) == 0u)
			return GUID64(0);

		const uint32_t index = glm::log2(mask);
		return index < info.CollisionGroupGUIDs.size() ? info.CollisionGroupGUIDs[index] : GUID64(0);
	}

	// Names must be unique and not empty, since scripts can look things up by name
	template<typename T>
	static void MakeNavNamesUnique(std::vector<T>& items, const std::string& defaultName, std::string_view kind)
	{
		for (size_t i = 0; i < items.size(); ++i)
		{
			T& item = items[i];
			auto IsTaken = [&items, i](const std::string& name)
			{
				for (size_t j = 0; j < i; ++j)
				{
					if (items[j].Name == name)
						return true;
				}
				return false;
			};

			const std::string baseName = item.Name.empty() ? defaultName : item.Name;
			std::string name = baseName;
			for (uint32_t suffix = 2u; IsTaken(name); ++suffix)
				name = baseName + " " + std::to_string(suffix);

			if (name != item.Name)
			{
				EG_CORE_WARN("[Project] The {} `{}` (ID: {}) was renamed to `{}`. Names must be unique and not empty", kind, item.Name, item.ID, name);
				item.Name = std::move(name);
			}
		}
	}

	void ValidateAreaOverrides(std::vector<AINavigation::AreaOverride>& overrides, std::span<const AINavigation::Area> areas)
	{
		std::vector<AINavigation::AreaOverride> valid;
		valid.reserve(overrides.size());
		for (AINavigation::AreaOverride areaOverride : overrides)
		{
			const bool bUnknownArea = std::ranges::none_of(areas, [&areaOverride](const AINavigation::Area& area) { return area.ID == areaOverride.AreaID; });
			if (bUnknownArea || AINavigation::FindAreaOverride(valid, areaOverride.AreaID))
				continue;

			areaOverride.Clamp();
			valid.push_back(areaOverride);
		}
		overrides = std::move(valid);
	}

	static void ValidateNavAreas(ProjectInfo& info)
	{
		AINavigation::Area defaultArea;
		defaultArea.ID = AINavigation::DefaultAreaID;
		defaultArea.Name = "Default";

		std::vector<AINavigation::Area> validAreas;
		validAreas.reserve(info.NavAreas.size() + 1u);
		for (AINavigation::Area& area : info.NavAreas)
		{
			if (area.ID == AINavigation::DefaultAreaID)
			{
				defaultArea.Cost = area.Cost;
				defaultArea.bBlocked = area.bBlocked;
				continue;
			}

			const bool bDuplicateID = std::ranges::any_of(validAreas, [&area](const AINavigation::Area& other) { return other.ID == area.ID; });
			if (area.ID == AINavigation::InvalidAreaID || bDuplicateID)
			{
				EG_CORE_ERROR("[Project] Skipping the navigation area `{}`. Its ID ({}) is invalid or already used", area.Name, area.ID);
				continue;
			}

			if (validAreas.size() + 1u == AINavigation::MaxAreas)
			{
				EG_CORE_ERROR("[Project] Skipping the navigation area `{}`. The engine supports at most {} areas", area.Name, AINavigation::MaxAreas);
				continue;
			}

			area.Clamp();
			validAreas.push_back(std::move(area));
		}
		defaultArea.Clamp();
		validAreas.push_back(std::move(defaultArea));
		info.NavAreas = std::move(validAreas);

		for (const AINavigation::Area& area : info.NavAreas)
			info.NextNavAreaID = glm::max(info.NextNavAreaID, area.ID + 1u);

		MakeNavNamesUnique(info.NavAreas, "Area", "navigation area");
	}

	// Makes the agent types usable: at least one, at most `MaxAgentTypes`, valid unique IDs and names, and a valid default type.
	// Areas must be validated first
	static void ValidateNavAgentTypes(ProjectInfo& info)
	{
		std::vector<AINavigation::AgentType> validTypes;
		validTypes.reserve(info.NavAgentTypes.size());
		for (AINavigation::AgentType& type : info.NavAgentTypes)
		{
			if (type.ID == AINavigation::InvalidAgentTypeID || type.ID == AINavigation::AutoAgentTypeID)
			{
				EG_CORE_ERROR("[Project] Skipping the navigation agent type `{}`. Its ID is invalid", type.Name);
				continue;
			}

			const bool bDuplicateID = std::any_of(validTypes.begin(), validTypes.end(), [&type](const AINavigation::AgentType& other) { return other.ID == type.ID; });
			if (bDuplicateID)
			{
				EG_CORE_ERROR("[Project] Skipping the navigation agent type `{}`. Its ID ({}) is already used", type.Name, type.ID);
				continue;
			}

			if (validTypes.size() == AINavigation::MaxAgentTypes)
			{
				EG_CORE_ERROR("[Project] Skipping the navigation agent type `{}`. The engine supports at most {} agent types", type.Name, AINavigation::MaxAgentTypes);
				continue;
			}

			type.Clamp();
			ValidateAreaOverrides(type.AreaOverrides, info.NavAreas);
			validTypes.push_back(std::move(type));
		}
		info.NavAgentTypes = std::move(validTypes);

		for (const AINavigation::AgentType& type : info.NavAgentTypes)
			info.NextNavAgentTypeID = glm::max(info.NextNavAgentTypeID, type.ID + 1u);

		if (info.NavAgentTypes.empty())
		{
			AINavigation::AgentType& type = info.NavAgentTypes.emplace_back();
			type.ID = info.NextNavAgentTypeID++;
			type.Name = "Default";
		}

		MakeNavNamesUnique(info.NavAgentTypes, "Agent Type", "navigation agent type");

		const bool bValidDefault = std::any_of(info.NavAgentTypes.begin(), info.NavAgentTypes.end(), [&info](const AINavigation::AgentType& type) { return type.ID == info.DefaultNavAgentTypeID; });
		if (!bValidDefault)
			info.DefaultNavAgentTypeID = info.NavAgentTypes.front().ID;
	}

	static void ValidateNavigation(ProjectInfo& info)
	{
		ValidateNavAreas(info); // First, since agent types refer to areas
		ValidateNavAgentTypes(info);
	}

	static void LoadAreaOverrides(const YAML::Node& node, std::vector<AINavigation::AreaOverride>& outOverrides)
	{
		outOverrides.clear();
		if (!node)
			return;

		for (const auto& overrideNode : node)
		{
			AINavigation::AreaOverride& areaOverride = outOverrides.emplace_back();
			areaOverride.AreaID = overrideNode["Area"].as<uint32_t>();
			if (auto n = overrideNode["Cost"])
				areaOverride.Cost = n.as<float>();
			if (auto n = overrideNode["Blocked"])
				areaOverride.bBlocked = n.as<bool>();
		}
	}

	static void SaveAreaOverrides(YAML::Emitter& out, const std::vector<AINavigation::AreaOverride>& overrides)
	{
		out << YAML::Key << "AreaOverrides" << YAML::Value << YAML::BeginSeq;
		for (const AINavigation::AreaOverride& areaOverride : overrides)
		{
			out << YAML::BeginMap;
			out << YAML::Key << "Area" << YAML::Value << areaOverride.AreaID;
			out << YAML::Key << "Cost" << YAML::Value << areaOverride.Cost;
			if (areaOverride.bBlocked)
				out << YAML::Key << "Blocked" << YAML::Value << true;
			out << YAML::EndMap;
		}
		out << YAML::EndSeq;
	}

	static void LoadNavigationSettings(const YAML::Node& node, ProjectInfo& info)
	{
		info.NavAgentTypes.clear();
		info.DefaultNavAgentTypeID = AINavigation::InvalidAgentTypeID;
		info.NextNavAgentTypeID = 1u;
		info.NavAreas.clear();
		info.NextNavAreaID = AINavigation::DefaultAreaID + 1u;

		if (node)
		{
			if (auto idNode = node["NextAreaID"])
				info.NextNavAreaID = glm::clamp(idNode.as<uint32_t>(), AINavigation::DefaultAreaID + 1u, AINavigation::InvalidAreaID - 1u);

			if (auto areasNode = node["Areas"])
			{
				for (const auto& areaNode : areasNode)
				{
					AINavigation::Area& area = info.NavAreas.emplace_back();
					area.ID = areaNode["ID"].as<uint32_t>();
					area.Name = areaNode["Name"].as<std::string>();
					area.DebugColor = areaNode["DebugColor"].as<glm::vec3>();
					area.Cost = areaNode["Cost"].as<float>();
					if (auto n = areaNode["Blocked"])
						area.bBlocked = n.as<bool>();
				}
			}

			if (auto idNode = node["NextAgentTypeID"])
				info.NextNavAgentTypeID = glm::clamp(idNode.as<uint32_t>(), 1u, AINavigation::InvalidAgentTypeID - 1u);
			if (auto defaultNode = node["DefaultAgentType"])
				info.DefaultNavAgentTypeID = defaultNode.as<uint32_t>();

			if (auto typesNode = node["AgentTypes"])
			{
				info.NavAgentTypes.reserve(AINavigation::MaxAgentTypes);
				for (const auto& typeNode : typesNode)
				{
					AINavigation::AgentType& type = info.NavAgentTypes.emplace_back();

					type.ID = typeNode["ID"].as<uint32_t>();
					if (auto n = typeNode["Name"])
						type.Name = n.as<std::string>();
					if (auto n = typeNode["DebugColor"])
						type.DebugColor = n.as<glm::vec3>();
					if (auto n = typeNode["Radius"])
						type.Radius = n.as<float>();
					if (auto n = typeNode["Height"])
						type.Height = n.as<float>();
					if (auto n = typeNode["MaxClimb"])
						type.MaxClimb = n.as<float>();
					if (auto n = typeNode["MaxSlope"])
						type.MaxSlope = n.as<float>();

					LoadAreaOverrides(typeNode["AreaOverrides"], type.AreaOverrides);
				}
			}
		}

		ValidateNavigation(info);
	}

	static void SaveNavigationSettings(YAML::Emitter& out, const ProjectInfo& info)
	{
		out << YAML::Key << "Navigation" << YAML::Value << YAML::BeginMap;
		out << YAML::Key << "DefaultAgentType" << YAML::Value << info.DefaultNavAgentTypeID;
		out << YAML::Key << "NextAgentTypeID" << YAML::Value << info.NextNavAgentTypeID;
		out << YAML::Key << "AgentTypes" << YAML::Value << YAML::BeginSeq;
		for (const AINavigation::AgentType& type : info.NavAgentTypes)
		{
			out << YAML::BeginMap;
			out << YAML::Key << "ID" << YAML::Value << type.ID;
			out << YAML::Key << "Name" << YAML::Value << type.Name;
			out << YAML::Key << "DebugColor" << YAML::Value << type.DebugColor;
			out << YAML::Key << "Radius" << YAML::Value << type.Radius;
			out << YAML::Key << "Height" << YAML::Value << type.Height;
			out << YAML::Key << "MaxClimb" << YAML::Value << type.MaxClimb;
			out << YAML::Key << "MaxSlope" << YAML::Value << type.MaxSlope;
			SaveAreaOverrides(out, type.AreaOverrides);
			out << YAML::EndMap;
		}
		out << YAML::EndSeq;

		out << YAML::Key << "NextAreaID" << YAML::Value << info.NextNavAreaID;
		out << YAML::Key << "Areas" << YAML::Value << YAML::BeginSeq;
		for (const AINavigation::Area& area : info.NavAreas)
		{
			out << YAML::BeginMap;
			out << YAML::Key << "ID" << YAML::Value << area.ID;
			out << YAML::Key << "Name" << YAML::Value << area.Name;
			out << YAML::Key << "DebugColor" << YAML::Value << area.DebugColor;
			out << YAML::Key << "Cost" << YAML::Value << area.Cost;
			if (area.bBlocked)
				out << YAML::Key << "Blocked" << YAML::Value << true;
			out << YAML::EndMap;
		}
		out << YAML::EndSeq;

		out << YAML::EndMap;
	}

	static void LoadUIScaleSettings(const YAML::Node& node, ProjectInfo& info)
	{
		info.UIScale = {};
		if (!node)
			return;

		if (auto resolutionNode = node["ReferenceResolution"])
			info.UIScale.ReferenceResolution = glm::max(resolutionNode.as<glm::uvec2>(), glm::uvec2(1u));
		if (auto modeNode = node["Mode"])
			info.UIScale.Mode = Utils::GetEnumFromName<UIScaleMode>(modeNode.as<std::string>());
		if (auto matchNode = node["MatchWidthOrHeight"])
			info.UIScale.MatchWidthOrHeight = glm::clamp(matchNode.as<float>(), 0.f, 1.f);
	}

	static void SaveUIScaleSettings(YAML::Emitter& out, const ProjectInfo& info)
	{
		out << YAML::Key << "UIScale" << YAML::Value << YAML::BeginMap;
		out << YAML::Key << "ReferenceResolution" << YAML::Value << info.UIScale.ReferenceResolution;
		out << YAML::Key << "Mode" << YAML::Value << Utils::GetEnumName(info.UIScale.Mode);
		out << YAML::Key << "MatchWidthOrHeight" << YAML::Value << info.UIScale.MatchWidthOrHeight;
		out << YAML::EndMap;
	}

	static void SaveSplashScreenSettings(YAML::Emitter& out, const GameSplashScreenSettings& settings)
	{
		out << YAML::Key << "Splash Screen" << YAML::Value << YAML::BeginMap;
		if (!settings.Image.empty())
			out << YAML::Key << "Image" << YAML::Value << Utils::AsString(settings.Image);
		if (!settings.Icon.empty())
			out << YAML::Key << "Icon" << YAML::Value << Utils::AsString(settings.Icon);
		if (!settings.Title.empty())
			out << YAML::Key << "Title" << YAML::Value << settings.Title;
		if (!settings.Subtitle.empty())
			out << YAML::Key << "Subtitle" << YAML::Value << settings.Subtitle;
		out << YAML::Key << "ShowTextOverImage" << YAML::Value << settings.bShowTextOverImage;
		out << YAML::Key << "TitleColor" << YAML::Value << settings.Colors.Title;
		out << YAML::Key << "SubtitleColor" << YAML::Value << settings.Colors.Subtitle;
		out << YAML::Key << "ProgressColor" << YAML::Value << settings.Colors.Progress;
		out << YAML::EndMap;
	}

	static void LoadSplashScreenSettings(const YAML::Node& node, GameSplashScreenSettings& settings)
	{
		settings = {};
		if (!node)
			return;

		auto clampColor = [](const glm::vec3& color) { return glm::clamp(color, glm::vec3(0.f), glm::vec3(1.f)); };
		if (auto imageNode = node["Image"])
			settings.Image = Utils::AsPath(imageNode.as<std::string>());
		if (auto iconNode = node["Icon"])
			settings.Icon = Utils::AsPath(iconNode.as<std::string>());
		if (auto titleNode = node["Title"])
			settings.Title = titleNode.as<std::string>();
		if (auto subtitleNode = node["Subtitle"])
			settings.Subtitle = subtitleNode.as<std::string>();
		if (auto showTextNode = node["ShowTextOverImage"])
			settings.bShowTextOverImage = showTextNode.as<bool>();
		if (auto colorNode = node["TitleColor"])
			settings.Colors.Title = clampColor(colorNode.as<glm::vec3>());
		if (auto colorNode = node["SubtitleColor"])
			settings.Colors.Subtitle = clampColor(colorNode.as<glm::vec3>());
		if (auto colorNode = node["ProgressColor"])
			settings.Colors.Progress = clampColor(colorNode.as<glm::vec3>());
	}

	// Absolute path to a file of the splash screen. Empty if it's not set, or doesn't exist
	static Path ResolveSplashScreenFile(const Path& baseFolder, const Path& path)
	{
		if (path.empty())
			return {};

		const Path fullPath = path.is_absolute() ? path : baseFolder / path;
		if (!std::filesystem::is_regular_file(fullPath))
		{
			EG_CORE_WARN("The splash screen's file doesn't exist: {}", fullPath);
			return {};
		}
		return std::filesystem::absolute(fullPath);
	}

	static void SaveCollisionGroups(YAML::Emitter& out, const ProjectInfo& info)
	{
		out << YAML::Key << "CollisionGroups" << YAML::Value;
		out << YAML::BeginSeq;
		for (const auto& groups : info.UserCollisionGroups)
		{
			out << YAML::BeginMap;
			out << YAML::Key << "Name" << YAML::Value << groups.first;
			out << YAML::Key << "Mask" << YAML::Value << groups.second;
			out << YAML::Key << "GUID" << YAML::Value << GetCollisionGroupGUID(info, groups.second);
			out << YAML::EndMap;
		}
		out << YAML::EndSeq;
	}

	namespace
	{
		// Everything a game build needs from the editor. It's gathered on the main thread when the build is requested,
		// so that the background thread doesn't read state that the editor might change while the build is running
		struct GameBuildInfo
		{
			Path OutputFolder;
			Path CorePath;
			Path GameExe;
			Path ProjectBinariesPath;
			ProjectInfo ProjectData; // Copy of the opened project info
			GUID StartupSceneGUID = GUID(0, 0);
			std::string RendererConfig; // Contents of `Config/RenderConfig.ini`
			Path SplashScreenImage; // Absolute. Empty if the project doesn't have one
			Path SplashScreenIcon;  // Absolute. Empty if the project doesn't have one
			ankerl::unordered_dense::set<GUID> ExcludedAssets;
			bool bScriptDebugging = false;
		};

		std::string FormatBytes(size_t bytes)
		{
			const char* units[] = { "B", "KB", "MB", "GB", "TB" };
			double value = double(bytes);
			size_t unit = 0;
			while (value >= 1024.0 && unit + 1 < std::size(units))
			{
				value /= 1024.0;
				++unit;
			}

			char buffer[32];
			snprintf(buffer, sizeof(buffer), unit == 0 ? "%.0f %s" : "%.1f %s", value, units[unit]);
			return buffer;
		}

		bool CopyBuildFile(const Path& from, const Path& to, AsyncTaskContext& task)
		{
			task.SetDetail(Utils::AsString(to.filename()));

			std::error_code error;
			std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, error);
			if (error)
			{
				EG_CORE_ERROR("Failed to copy `{}` to `{}`: {}", from, to, error.message());
				return false;
			}
			return true;
		}

		bool CopyBuildFolder(const Path& from, const Path& to, AsyncTaskContext& task)
		{
			namespace fs = std::filesystem;

			std::error_code error;
			std::vector<fs::directory_entry> entries;
			for (auto it = fs::recursive_directory_iterator(from, error); !error && it != fs::recursive_directory_iterator(); it.increment(error))
				entries.push_back(*it);

			if (error)
			{
				EG_CORE_ERROR("Failed to copy `{}` to `{}`: {}", from, to, error.message());
				return false;
			}

			fs::create_directories(to, error);
			for (size_t i = 0; i < entries.size(); ++i)
			{
				const auto& entry = entries[i];
				const Path destination = to / fs::relative(entry.path(), from, error);
				if (!error)
				{
					if (entry.is_directory(error))
					{
						fs::create_directories(destination, error);
					}
					else
					{
						task.SetDetail(Utils::AsString(entry.path().filename()));
						fs::create_directories(destination.parent_path(), error);
						if (!error)
							fs::copy_file(entry.path(), destination, fs::copy_options::overwrite_existing, error);
					}
				}

				if (error)
				{
					EG_CORE_ERROR("Failed to copy `{}` to `{}`: {}", entry.path(), destination, error.message());
					return false;
				}
				task.SetProgress(i + 1, entries.size());
			}
			return true;
		}

		// Executed on a background thread
		AsyncTaskResult BuildGame(const GameBuildInfo& info, AsyncTaskContext& task)
		{
			namespace fs = std::filesystem;

			const Path assetPackPath = info.OutputFolder / "Data" / (info.ProjectData.Name + AssetManager::GetAssetPackExtension());
			const Path shaderPackPath = info.OutputFolder / Project::GetShaderPackRelativePath();

			// Packs are written into temporary files first, and are moved into place at the very end.
			// So a cancelled or a failed build doesn't leave a half-written build behind
			const Path assetPackTempPath = Path(assetPackPath) += ".tmp";
			const Path shaderPackTempPath = Path(shaderPackPath) += ".tmp";

			auto removeTempFiles = [&]()
			{
				std::error_code error;
				fs::remove(assetPackTempPath, error);
				fs::remove(shaderPackTempPath, error);
			};
			auto onCancelled = [&]()
			{
				removeTempFiles();
				EG_CORE_WARN("The game build was cancelled");
				return AsyncTaskResult::Cancelled;
			};
			auto onFailed = [&](const std::string& reason)
			{
				removeTempFiles();
				EG_CORE_ERROR("Failed to build the game. {}", reason);
				return AsyncTaskResult::Failed;
			};

			// Progress bar is split between steps based on how long they usually take

			// 1. Shader pack
			ScopedDataBuffer shaderPack;
			{
				AsyncTaskProgressScope progress(0.00f, 0.05f);
				task.SetStatus("Packing shaders");
				task.SetDetail({});

				YAML::Emitter shaderPackOut;
				ShaderManager::BuildShaderPack(shaderPackOut);
				if (task.IsCancelRequested())
					return onCancelled();

				size_t totalSize = sizeof(AssetHeader);
				const std::string yamlStr = shaderPackOut.c_str();
				AssetHeader header = Utils::CreateHeader(yamlStr, &totalSize);
				ScopedDataBuffer build(totalSize);

				size_t offset = 0;
				Utils::WriteToBuffer(build, &header, sizeof(header), &offset);
				Utils::WriteStringToBuffer(build, yamlStr, &offset);

				shaderPack = Compressor::Compress(build);
				if (!shaderPack)
					return onFailed("Couldn't compress the shader pack");
			}

			// 2. Read all assets into one buffer
			ScopedDataBuffer build;
			{
				AsyncTaskProgressScope progress(0.05f, 0.35f);
				task.SetStatus("Packing assets");

				ScopedDataBuffer assetPack = AssetManager::BuildAssetPack(&info.ExcludedAssets); // Reports progress itself
				if (task.IsCancelRequested())
					return onCancelled();
				if (!assetPack)
					return onFailed("Couldn't pack the assets");
				if (!info.ExcludedAssets.empty())
					EG_CORE_INFO("{} unused asset(s) weren't packed into the game build", info.ExcludedAssets.size());

				task.SetDetail({});

				size_t totalSize = sizeof(AssetHeader);
				const size_t assetPackOffset = Utils::AddSize(assetPack, &totalSize);

				YAML::Emitter out;
				out << YAML::BeginMap;
				out << YAML::Key << "Name" << YAML::Value << info.ProjectData.Name;
				out << YAML::Key << "Version" << YAML::Value << info.ProjectData.Version;

				if (!info.StartupSceneGUID.IsNull())
					out << YAML::Key << "StartupScene" << YAML::Value << info.StartupSceneGUID;
				out << YAML::Key << "PauseWhenMinimized" << YAML::Value << info.ProjectData.bPauseWhenMinimized;

				out << YAML::Key << "AssetPackSize" << assetPack.Size();
				out << YAML::Key << "AssetPackOffset" << assetPackOffset;

				SaveCollisionGroups(out, info.ProjectData);
				SaveUIScaleSettings(out, info.ProjectData);
				SaveNavigationSettings(out, info.ProjectData);
				out << YAML::EndMap;

				const std::string yamlStr = out.c_str();
				AssetHeader header = Utils::CreateHeader(yamlStr, &totalSize);
				build = ScopedDataBuffer(totalSize);

				size_t offset = 0;
				Utils::WriteToBuffer(build, &header, sizeof(header), &offset);
				Utils::WriteToBuffer(build, assetPack, &offset);
				Utils::WriteStringToBuffer(build, yamlStr, &offset);
			}

			// 3. Compress
			ScopedDataBuffer compressed;
			{
				AsyncTaskProgressScope progress(0.35f, 0.92f);
				task.SetStatus("Compressing assets");

				const std::string totalSizeStr = FormatBytes(build.Size());
				compressed = Compressor::Compress(build, [&task, &totalSizeStr](size_t processed, size_t total)
				{
					task.SetProgress(processed, total);
					task.SetDetail(FormatBytes(processed) + " / " + totalSizeStr);
					return !task.IsCancelRequested();
				});

				if (task.IsCancelRequested())
					return onCancelled();
				if (!compressed)
					return onFailed("Couldn't compress the asset pack");

				build.Release();
			}

			// 4. Write the packs into temporary files
			{
				AsyncTaskProgressScope progress(0.92f, 0.95f);
				task.SetStatus("Writing packs");

				task.SetDetail(Utils::AsString(assetPackPath.filename()));
				if (!FileSystem::Write(assetPackTempPath, compressed))
					return onFailed("Couldn't write " + Utils::AsString(assetPackTempPath));

				task.SetDetail(Utils::AsString(shaderPackPath.filename()));
				if (!FileSystem::Write(shaderPackTempPath, shaderPack))
					return onFailed("Couldn't write " + Utils::AsString(shaderPackTempPath));
			}

			if (task.IsCancelRequested())
				return onCancelled();

			// 5. Game packs are built and ready. Which means we're almost done,
			// so it doesn't make much sense to let it be canceled at this point
			task.SetCancelable(false);
			{
				AsyncTaskProgressScope progress(0.95f, 1.00f);
				task.SetStatus("Copying game files");

				const std::string projectScriptsFilename = info.ProjectData.Name + ".dll";
				bool bSuccess = true;
				{
					AsyncTaskProgressScope filesProgress(0.0f, 0.3f);
					bSuccess = bSuccess && CopyBuildFile(info.GameExe, info.OutputFolder / (info.ProjectData.Name + ".exe"), task);
					bSuccess = bSuccess && CopyBuildFile(info.CorePath / "Eagle-Scripts.dll", info.OutputFolder / "Eagle-Scripts.dll", task);
					bSuccess = bSuccess && CopyBuildFile(info.ProjectBinariesPath / projectScriptsFilename, info.OutputFolder / projectScriptsFilename, task);
					bSuccess = bSuccess && CopyBuildFile(info.CorePath / "assimp-vc143-mt.dll", info.OutputFolder / "assimp-vc143-mt.dll", task);
					bSuccess = bSuccess && CopyBuildFile(info.CorePath / "mono-2.0-sgen.dll", info.OutputFolder / "mono-2.0-sgen.dll", task);
#ifdef EG_DEBUG
					bSuccess = bSuccess && CopyBuildFile(info.CorePath / "fmodL.dll", info.OutputFolder / "fmodL.dll", task);
#else
					bSuccess = bSuccess && CopyBuildFile(info.CorePath / "fmod.dll", info.OutputFolder / "fmod.dll", task);
#endif

					// The debugger needs the scripts' symbols
					const std::string projectSymbolsFilename = info.ProjectData.Name + ".pdb";
					if (info.bScriptDebugging)
					{
						auto copySymbols = [&](const Path& from, const Path& to)
						{
							std::error_code error;
							if (fs::exists(from, error))
								CopyBuildFile(from, to, task); // Not a reason to fail the build
							else
								EG_CORE_WARN("`{}` is missing. The game's scripts can't be debugged without it", from);
						};
						copySymbols(info.CorePath / "Eagle-Scripts.pdb", info.OutputFolder / "Eagle-Scripts.pdb");
						copySymbols(info.ProjectBinariesPath / projectSymbolsFilename, info.OutputFolder / projectSymbolsFilename);
					}
					else
					{
						// Remove symbols left behind by an earlier build with script debugging
						std::error_code error;
						fs::remove(info.OutputFolder / "Eagle-Scripts.pdb", error);
						fs::remove(info.OutputFolder / projectSymbolsFilename, error);
					}
				}
				{
					AsyncTaskProgressScope monoProgress(0.3f, 0.9f);
					bSuccess = bSuccess && CopyBuildFolder(info.CorePath / "mono", info.OutputFolder / "mono", task);
				}
				if (!bSuccess)
					return onFailed("Couldn't copy the game files. See the errors above");

				// Splash screen. The image & icon are copied into `Data`, the settings are written next to them.
				// So that the game can show its splash screen before it loads anything
				{
					task.SetDetail("Splash screen");
					const Path dataFolder = info.OutputFolder / "Data";
					fs::create_directories(dataFolder);

					// Remove files from a previous build are removed
					for (const std::string& extension : Project::GetSplashScreenImageExtensions())
					{
						fs::remove(dataFolder / (Path("Splash") += extension));
						fs::remove(dataFolder / (Path("Icon") += extension));
					}

					auto copyImage = [&](const Path& source, const char* name) -> std::optional<Path>
					{
						std::string extension = Utils::AsString(source.extension());
						std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return char(std::tolower(c)); });
						const Path filename = Path(name) += extension;
						if (!CopyBuildFile(source, dataFolder / filename, task))
							return std::nullopt;
						return filename;
					};

					GameSplashScreenSettings settings = info.ProjectData.SplashScreen;
					settings.Image.clear();
					settings.Icon.clear();
					if (!info.SplashScreenImage.empty())
					{
						std::optional<Path> image = copyImage(info.SplashScreenImage, "Splash");
						if (!image)
							return onFailed("Couldn't copy the splash screen image");
						settings.Image = *image;
					}
					if (!info.SplashScreenIcon.empty())
					{
						std::optional<Path> icon = copyImage(info.SplashScreenIcon, "Icon");
						if (!icon)
							return onFailed("Couldn't copy the icon");
						settings.Icon = *icon;

						// The icon the OS shows for the executable itself
						const Path gameExe = info.OutputFolder / (info.ProjectData.Name + ".exe");
						if (!Utils::SetExecutableIcon(gameExe, info.SplashScreenIcon))
							EG_CORE_WARN("Couldn't set the icon of the game's executable. It's still used by the game's window. See the errors above");
					}

					YAML::Emitter out;
					out << YAML::BeginMap;
					out << YAML::Key << "ProjectName" << YAML::Value << info.ProjectData.Name;
					SaveSplashScreenSettings(out, settings);
					out << YAML::EndMap;

					std::ofstream fout(info.OutputFolder / Project::GetGameBuildSplashScreenRelativePath());
					fout << out.c_str();
					if (!fout)
						return onFailed("Couldn't write " + Utils::AsString(info.OutputFolder / Project::GetGameBuildSplashScreenRelativePath()));
				}

				// Build settings. Only builds with script debugging have the file
				{
					const Path settingsPath = info.OutputFolder / Project::GetGameDebuggingSettingsRelativePath();
					task.SetDetail(Utils::AsString(settingsPath.filename()));

					if (info.bScriptDebugging)
					{
						YAML::Emitter out;
						out << YAML::BeginMap;
						out << YAML::Key << "ScriptDebugging" << YAML::Value << true;
						out << YAML::EndMap;

						std::ofstream fout(settingsPath);
						fout << out.c_str();
						if (!fout)
							return onFailed("Couldn't write " + Utils::AsString(settingsPath));
					}
					else
					{
						// Remove the file of an earlier build with script debugging. Otherwise, this build would be debuggable too
						std::error_code error;
						fs::remove(settingsPath, error);
						if (error)
							return onFailed("Couldn't remove " + Utils::AsString(settingsPath) + ": " + error.message());
					}
				}

				// Renderer config
				{
					task.SetDetail("RenderConfig.ini");
					const Path configFolder = info.OutputFolder / "Config";
					std::error_code error;
					fs::create_directories(configFolder, error);

					std::ofstream fout(configFolder / "RenderConfig.ini");
					fout << info.RendererConfig;
					if (!fout)
						return onFailed("Couldn't write " + Utils::AsString(configFolder / "RenderConfig.ini"));
				}

				// Move the packs into place
				{
					task.SetDetail({});
					std::error_code error;
					fs::rename(assetPackTempPath, assetPackPath, error);
					if (error)
						return onFailed("Couldn't move the asset pack into place: " + error.message());

					fs::rename(shaderPackTempPath, shaderPackPath, error);
					if (error)
						return onFailed("Couldn't move the shader pack into place: " + error.message());
				}
			}

			EG_CORE_INFO("The game was built successfully: {}", info.OutputFolder);
			if (info.bScriptDebugging)
				EG_CORE_WARN("The game was built with script debugging and it lets script debuggers attach to it. It's not recommended to give this build to players");
			return AsyncTaskResult::Succeeded;
		}
	}
	
	bool Project::Create(const ProjectInfo& info)
	{
		namespace fs = std::filesystem;

		if (!fs::exists(info.BasePath))
			fs::create_directory(info.BasePath);

		if (!fs::is_directory(info.BasePath))
		{
			EG_CORE_ERROR("Couldn't create project at: {}. It's not a folder!", info.BasePath);
			return false;
		}

		// Checking if folder already contains another eagle project
		for (auto& dirEntry : fs::directory_iterator(info.BasePath))
		{
			if (fs::is_directory(dirEntry))
				continue;

			const Path filepath = dirEntry;
			if (!filepath.has_extension())
				continue;
			
			if (Utils::HasExtension(filepath, GetExtension()))
			{
				EG_CORE_ERROR("Couldn't create project at: {}. This folder already contains another Eagle project!", info.BasePath);
				return false;
			}
		}

		const fs::path contentPath = info.BasePath / "Content";

		fs::create_directory(contentPath);
		fs::create_directory(info.BasePath / "Binaries");
		fs::create_directory(info.BasePath / "Source");
		fs::create_directory(info.BasePath / "Config");

		fs::copy(Application::GetCorePath() / "assets/meshes/Cube.egasset", contentPath / "Cube.egasset");
		fs::copy(Application::GetCorePath() / "assets/meshes/Sphere.egasset", contentPath / "Sphere.egasset");
		fs::copy(Application::GetCorePath() / "default_imgui_layout.ini", info.BasePath / "Config" / "imgui.ini");

		// Git ignore
		{
			std::ofstream fout(info.BasePath / ".gitignore");
			fout << "Binaries/*\n";
			fout << "Cache/*\n";
			fout << "Saved/*\n";
			fout << "Config/imgui.ini\n";
		}

		ProjectInfo validatedInfo = info;
		ValidateNavigation(validatedInfo);
		Save(validatedInfo);

		GenerateSolution(info);

		EG_CORE_INFO("Created project at: {}", info.BasePath);

		return true;
	}
	
	bool Project::Open(const Path& filepath)
	{
		if (!std::filesystem::exists(filepath))
		{
			EG_CORE_ERROR("Couldn't open a project at: {}. The file doesn't exist!", filepath);
			return {};
		}

		if (!Utils::HasExtension(filepath, GetExtension()))
		{
			EG_CORE_ERROR("Couldn't open a project at: {}. It's not a project file!", filepath);
			return false;
		}

		if (!Load(filepath, &s_Info))
			return false;

		Application::OnProjectChanged(true);
		EG_CORE_INFO("Opened project at: {}", s_Info.BasePath);

		return true;
	}
	
	bool Project::Close()
	{
		if (!Project::IsOpened())
		{
			EG_CORE_ERROR("Failed to close the project. There's no an opened project!");
			return false;
		}

		if (!Application::IsGame())
			Save();

		EG_CORE_INFO("Closed project at: {}", s_Info.BasePath);
		s_Info = {};
		Application::OnProjectChanged(false);

		return true;
	}
	
	void Project::GenerateSolution(const ProjectInfo& info)
	{
		const std::string vsVersions[] = { "vs2022", "vs2019" };

		const std::string eagleDir = Utils::AsString(std::filesystem::absolute(Application::GetCorePath().parent_path()));
		std::string args = std::string(" --file=" + eagleDir + "/premake5_project.lua ") + "--projectname=" + info.Name
			+ " --projectdir=" + Utils::AsString(info.BasePath) + " --eagledir=" + eagleDir;

		for (const auto& version : vsVersions)
		{
			const int result = Utils::Execute(Utils::AsPath(eagleDir) / "vendor/premake/premake5.exe", version + args);
			if (result == 0)
			{
				EG_CORE_INFO("Successfully generated {} solution files: {}", version, info.BasePath);
				break;
			}
			EG_CORE_ERROR("Failed to generate {} solution files: {}", version, info.BasePath);
		}
	}
	
	void Project::Build(const Path& outputFolder, const std::vector<GUID>& excludedAssets, bool bScriptDebugging)
	{
		Ref<ImGuiLayer>& imguiLayer = Application::Get().GetImGuiLayer();

		const Path gameExeFile = Application::GetCorePath() / EG_GAME_EXE_NAME;
		if (!std::filesystem::exists(gameExeFile))
		{
			imguiLayer->AddMessage("Failed to build the game. Game executable (" EG_GAME_EXE_NAME ") is missing. Please, build the `Eagle-Game` project in the same configuration as the editor!");
			return;
		}

		if (s_bGameBuildInProgress)
		{
			imguiLayer->AddMessage("The game is already being built. Please, wait for it to finish");
			return;
		}

		// Gather everything that's needed from the editor now. The build itself runs on a background thread
		auto info = MakeRef<GameBuildInfo>();
		info->OutputFolder = outputFolder;
		info->CorePath = Application::GetCorePath();
		info->GameExe = gameExeFile;
		info->ProjectBinariesPath = GetBinariesPath();
		info->ProjectData = s_Info;
		if (s_Info.GameStartupScene)
			info->StartupSceneGUID = s_Info.GameStartupScene->GetGUID();
		info->ExcludedAssets.insert(excludedAssets.begin(), excludedAssets.end());
		info->ExcludedAssets.erase(info->StartupSceneGUID); // Just in case
		info->bScriptDebugging = bScriptDebugging;
		info->SplashScreenImage = ResolveSplashScreenFile(s_Info.BasePath, s_Info.SplashScreen.Image);
		info->SplashScreenIcon = ResolveSplashScreenFile(s_Info.BasePath, s_Info.SplashScreen.Icon);

		// Renderer config
		{
			const auto& currentScene = Scene::GetCurrentScene();
			const auto rendererOptions = currentScene ? currentScene->GetSceneRenderer()->GetOptions() : SceneRendererSettings{};

			YAML::Emitter outRenderer;
			const bool bVSync = Application::Get().GetWindow().IsVSync();
			outRenderer << YAML::BeginMap;
			outRenderer << YAML::Key << "VSync" << YAML::Value << bVSync;
			outRenderer << YAML::Key << "Fullscreen" << YAML::Value << true;
			Serializer::SerializeRendererSettings(outRenderer, rendererOptions);
			outRenderer << YAML::EndMap;
			info->RendererConfig = outRenderer.c_str();
		}

		s_bGameBuildInProgress = true;

		AsyncTaskDesc desc;
		desc.Name = "Building the game";
		desc.bCancelable = true;
		desc.bModal = true; // The editor shouldn't change assets while they're being packed

		AsyncTaskManager::Submit(desc,
			[info](AsyncTaskContext& task) { return BuildGame(*info, task); },
			[](AsyncTaskResult result)
			{
				s_bGameBuildInProgress = false;

				Ref<ImGuiLayer>& imguiLayer = Application::Get().GetImGuiLayer();
				switch (result)
				{
					case AsyncTaskResult::Succeeded:
						imguiLayer->AddMessage("The build finished successfully!");
						break;
					case AsyncTaskResult::Failed:
						imguiLayer->AddMessage("Failed to build the game. See logs for more details");
						break;
					case AsyncTaskResult::Cancelled:
						break; // No need for a popup, since the user cancelled it
				}
			});
	}
	
	void Project::OpenGameBuild(const Path& filepath)
	{
		const Path& assetPackPath = filepath;
		ScopedDataBuffer compressedData = FileSystem::Read(assetPackPath);
		if (!compressedData)
		{
			EG_CORE_CRITICAL("Failed to load the asset pack: {}", assetPackPath);
			exit(-1);
		}

		ScopedDataBuffer data = Compressor::Decompress(compressedData);

		YAML::Node baseNode;
		Utils::ReadYAML(data, &baseNode);

		const size_t assetPackSize = baseNode["AssetPackSize"].as<size_t>();
		const size_t assetPackOffset = baseNode["AssetPackOffset"].as<size_t>();

		s_Info.Name = baseNode["Name"].as<std::string>();
		s_Info.Version = baseNode["Version"].as<glm::uvec3>();
		s_Info.BasePath = Application::GetCorePath();

		GUID startupSceneGUID = GUID(0, 0);
		if (auto startupSceneNode = baseNode["StartupScene"])
		{
			startupSceneGUID = startupSceneNode.as<GUID>();
		}

		if (auto node = baseNode["PauseWhenMinimized"])
			s_Info.bPauseWhenMinimized = node.as<bool>();

		LoadCollisionGroups(baseNode["CollisionGroups"], s_Info);
		LoadUIScaleSettings(baseNode["UIScale"], s_Info);
		LoadNavigationSettings(baseNode["Navigation"], s_Info);

		DataBuffer assetPack(assetPackSize);
		Utils::ReadBinary(data.GetDataBuffer(), assetPackSize, assetPackOffset, &assetPack);
		Application::Get().CallNextFrame([assetPack, startupSceneGUID]() mutable
		{
			AssetManager::InitGame(assetPack);
			assetPack.Release();

			Ref<Asset> asset;
			if (AssetManager::Get(startupSceneGUID, &asset))
				s_Info.GameStartupScene = Cast<AssetScene>(asset);
		});
	}

	void Project::Save()
	{
		if (Project::IsOpened())
			Save(s_Info);
	}
	
	void Project::Save(const ProjectInfo& info)
	{
		YAML::Emitter out;
		out << YAML::BeginMap;

		out << YAML::Key << "Engine Version" << YAML::Value << EG_VERSION;
		out << YAML::Key << "Name" << YAML::Value << info.Name;
		out << YAML::Key << "Project Version" << YAML::Value << info.Version;
		if (info.GameStartupScene)
			out << YAML::Key << "Game Startup Scene" << YAML::Value << info.GameStartupScene->GetGUID();
		out << YAML::Key << "PauseWhenMinimized" << YAML::Value << info.bPauseWhenMinimized;
		out << YAML::Key << "AutoThumbnail" << YAML::Value << info.bAutoThumbnail;
		SaveSplashScreenSettings(out, info.SplashScreen);

		SaveCollisionGroups(out, info);
		SaveUIScaleSettings(out, info);
		SaveNavigationSettings(out, info);

		out << YAML::EndMap;

		std::ofstream fout(info.BasePath / (info.Name + GetExtension()));
		fout << out.c_str();
		fout.close();
	}

	void Project::OnProjectOpenProcessed()
	{
		Load(GetProjectFilePath(), &s_Info); // Required to correctly load `StartupScene`. Previously, it was not loaded because AssetManager wasn't initialized
	}

	void Project::AddUserCollisionGroup(const CollisionGroupInfo& group, const GUID64& guid)
	{
		if ((s_Info.AllCollisionGroupsMask & s_CollisionGroupAny) == s_CollisionGroupAny)
		{
			constexpr uint32_t builtinGroupsCount = (uint32_t)magic_enum::enum_count<CollisionGroup>();
			constexpr uint32_t maxUserGroups = s_MaxCollisionGroups - builtinGroupsCount;

			EG_CORE_ERROR("Failed to add a new user collision group `{}`. The engine only supports {} groups, and {} of them are built-in. Which means the engine only supports {} user collision groups",
				group.first, s_MaxCollisionGroups, builtinGroupsCount, maxUserGroups);
			return;
		}

		const uint32_t& mask = group.second;
		if ((s_Info.AllCollisionGroupsMask & mask) == 0)
		{
			s_Info.AllCollisionGroupsMask |= mask;
			s_Info.AllCollisionGroups.push_back(group);
			s_Info.UserCollisionGroups.push_back(group);
			const uint32_t index = glm::log2(mask);
			s_Info.CollisionGroupGUIDs[index] = guid;
			OnCollisionGroupsChanged(s_Info);
		}
		else
		{
			EG_CORE_ERROR("Failed to add a new user collision group. Group with its mask already exists! Mask: {}", mask);
			EG_CORE_ASSERT(!"Mask collision");
		}
	}

	void Project::AddUserCollisionGroup(const std::string& name)
	{
		constexpr uint32_t builtinGroupsCount = (uint32_t)magic_enum::enum_count<CollisionGroup>();
		constexpr uint32_t maxUserGroups = s_MaxCollisionGroups - builtinGroupsCount;

		if ((s_Info.AllCollisionGroupsMask & s_CollisionGroupAny) == s_CollisionGroupAny)
		{
			EG_CORE_ERROR("Failed to add a new user collision group. The engine only supports {} groups, and {} of them are built-in. Which means the engine only supports {} user collision groups",
				s_MaxCollisionGroups, builtinGroupsCount, maxUserGroups);
			return;
		}

		// Find first unused bit
		const CollisionGroup lastBuiltin = magic_enum::enum_value<CollisionGroup>(builtinGroupsCount - 1); // Get by index
		uint32_t mask = (uint32_t)lastBuiltin << 1; // Skip all built in masks
		while (true)
		{
			if ((s_Info.AllCollisionGroupsMask & mask) == 0u)
			{
				break;
			}
			mask <<= 1;
		}

		CollisionGroupInfo newGroup;
		newGroup.first = name;
		newGroup.second = mask;
		AddUserCollisionGroup(newGroup, GUID64{});
	}

	void Project::RemoveUserCollisionGroup(uint32_t mask)
	{
		auto eraseGroupFunc = [](std::vector<CollisionGroupInfo>& groups, uint32_t mask)
		{
			auto it = std::find_if(groups.begin(), groups.end(), [mask](const CollisionGroupInfo& group)
			{
				return group.second == mask;
			});
			if (it != groups.end())
				groups.erase(it);
		};

		eraseGroupFunc(s_Info.AllCollisionGroups, mask);
		eraseGroupFunc(s_Info.UserCollisionGroups, mask);
		s_Info.AllCollisionGroupsMask &= (~mask);

		const uint32_t index = glm::log2(mask);
		s_Info.CollisionGroupGUIDs[index] = GUID64(0);
		OnCollisionGroupsChanged(s_Info);
	}

	void Project::RenameUserCollisionGroup(uint32_t mask, const std::string& newName)
	{
		auto renameGroupFunc = [](std::vector<CollisionGroupInfo>& groups, uint32_t mask, const std::string& newName)
		{
			auto it = std::find_if(groups.begin(), groups.end(), [mask](const CollisionGroupInfo& group)
			{
				return group.second == mask;
			});
			if (it != groups.end())
				it->first = newName;
		};

		renameGroupFunc(s_Info.AllCollisionGroups, mask, newName);
		renameGroupFunc(s_Info.UserCollisionGroups, mask, newName);
	}

	bool Project::CanAddUserCollisionGroup()
	{
		return s_Info.AllCollisionGroups.size() < s_MaxCollisionGroups;
	}

	GUID64 Project::GetCollisionGroupGUIDByMask(uint32_t mask)
	{
		return GetCollisionGroupGUID(s_Info, mask);
	}

	const AINavigation::AgentType* Project::FindNavAgentType(uint32_t id)
	{
		if (id == AINavigation::InvalidAgentTypeID || id == AINavigation::AutoAgentTypeID)
			return nullptr;

		for (const auto& type : s_Info.NavAgentTypes)
		{
			if (type.ID == id)
				return &type;
		}

		return nullptr;
	}

	const AINavigation::AgentType* Project::FindNavAgentTypeByName(std::string_view name)
	{
		for (const auto& type : s_Info.NavAgentTypes)
		{
			if (type.Name == name)
				return &type;
		}

		return nullptr;
	}

	const AINavigation::AgentType& Project::GetDefaultNavAgentType()
	{
		if (const AINavigation::AgentType* type = FindNavAgentType(s_Info.DefaultNavAgentTypeID))
			return *type;

		static const AINavigation::AgentType s_Fallback{};
		return s_Fallback;
	}

	void Project::SetDefaultNavAgentType(uint32_t id)
	{
		if (!FindNavAgentType(id))
		{
			EG_CORE_ERROR("[Project] Failed to set the default navigation agent type. There's no type with ID {}", id);
			return;
		}

		s_Info.DefaultNavAgentTypeID = id;
	}

	uint32_t Project::AddNavAgentType(const std::string& name)
	{
		if (!CanAddNavAgentType())
		{
			EG_CORE_ERROR("[Project] Failed to add a navigation agent type. The engine supports at most {} agent types", AINavigation::MaxAgentTypes);
			return AINavigation::InvalidAgentTypeID;
		}
		if (s_Info.NextNavAgentTypeID == AINavigation::InvalidAgentTypeID)
		{
			EG_CORE_ERROR("[Project] Failed to add a navigation agent type. There are no IDs left");
			return AINavigation::InvalidAgentTypeID;
		}

		const std::string baseName = name.empty() ? "Agent Type" : name;
		std::string uniqueName = baseName;
		for (uint32_t suffix = 2u; !IsNavAgentTypeNameAvailable(uniqueName); ++suffix)
			uniqueName = baseName + " " + std::to_string(suffix);

		AINavigation::AgentType& type = s_Info.NavAgentTypes.emplace_back();
		type.ID = s_Info.NextNavAgentTypeID++;
		type.Name = std::move(uniqueName);

		return type.ID;
	}

	bool Project::RemoveNavAgentType(uint32_t id)
	{
		if (!CanRemoveNavAgentType())
		{
			EG_CORE_ERROR("[Project] Failed to remove the navigation agent type. At least one agent type must exist");
			return false;
		}

		auto& types = s_Info.NavAgentTypes;
		auto it = std::find_if(types.begin(), types.end(), [id](const AINavigation::AgentType& type) { return type.ID == id; });
		if (it == types.end())
		{
			EG_CORE_ERROR("[Project] Failed to remove the navigation agent type. There's no type with ID {}", id);
			return false;
		}

		types.erase(it);

		if (s_Info.DefaultNavAgentTypeID == id)
			s_Info.DefaultNavAgentTypeID = types.front().ID;

		return true;
	}

	bool Project::IsNavAgentTypeNameAvailable(std::string_view name, uint32_t exceptID)
	{
		if (name.empty())
			return false;

		for (const auto& type : s_Info.NavAgentTypes)
		{
			if (type.ID != exceptID && type.Name == name)
				return false;
		}

		return true;
	}

	bool Project::RenameNavAgentType(uint32_t id, const std::string& name)
	{
		if (!IsNavAgentTypeNameAvailable(name, id))
			return false;

		for (auto& type : s_Info.NavAgentTypes)
		{
			if (type.ID == id)
			{
				type.Name = name;
				return true;
			}
		}

		return false;
	}

	void Project::SetNavAgentType(const AINavigation::AgentType& newType)
	{
		for (auto& type : s_Info.NavAgentTypes)
		{
			if (type.ID == newType.ID)
			{
				type.DebugColor = newType.DebugColor;
				type.Radius = newType.Radius;
				type.Height = newType.Height;
				type.MaxClimb = newType.MaxClimb;
				type.MaxSlope = newType.MaxSlope;
				type.AreaOverrides = newType.AreaOverrides;
				type.Clamp();
				ValidateAreaOverrides(type.AreaOverrides, s_Info.NavAreas);

				return;
			}
		}

		EG_CORE_ERROR("[Project] Failed to change the navigation agent type. There's no type with ID {}", newType.ID);
	}

	// ---------- Nav areas ----------
	const AINavigation::Area* Project::FindNavArea(uint32_t id)
	{
		for (const auto& area : s_Info.NavAreas)
		{
			if (area.ID == id)
				return &area;
		}

		return nullptr;
	}

	const AINavigation::Area* Project::FindNavAreaByName(std::string_view name)
	{
		for (const auto& area : s_Info.NavAreas)
		{
			if (area.Name == name)
				return &area;
		}

		return nullptr;
	}

	bool Project::IsNavAreaNameAvailable(std::string_view name, uint32_t exceptID)
	{
		if (name.empty())
			return false;

		for (const auto& area : s_Info.NavAreas)
		{
			if (area.ID != exceptID && area.Name == name)
				return false;
		}

		return true;
	}

	uint32_t Project::AddNavArea(const std::string& name)
	{
		if (!CanAddNavArea())
		{
			EG_CORE_ERROR("[Project] Failed to add a navigation area. The engine supports at most {} areas", AINavigation::MaxAreas);
			return AINavigation::InvalidAreaID;
		}

		if (s_Info.NextNavAreaID == AINavigation::InvalidAreaID)
		{
			EG_CORE_ERROR("[Project] Failed to add a navigation area. There are no IDs left");
			return AINavigation::InvalidAreaID;
		}

		const std::string baseName = name.empty() ? "Area" : name;
		std::string uniqueName = baseName;
		for (uint32_t suffix = 2u; !IsNavAreaNameAvailable(uniqueName); ++suffix)
			uniqueName = baseName + " " + std::to_string(suffix);

		// Right above Default, which is always the last one
		AINavigation::Area area;
		area.ID = s_Info.NextNavAreaID++;
		area.Name = std::move(uniqueName);
		s_Info.NavAreas.insert(s_Info.NavAreas.end() - 1, area);

		return area.ID;
	}

	bool Project::RemoveNavArea(uint32_t id)
	{
		if (id == AINavigation::DefaultAreaID)
		{
			EG_CORE_ERROR("[Project] Failed to remove the navigation area. Default can't be removed");
			return false;
		}

		auto& areas = s_Info.NavAreas;
		auto it = std::find_if(areas.begin(), areas.end(), [id](const AINavigation::Area& area) { return area.ID == id; });
		if (it == areas.end())
		{
			EG_CORE_ERROR("[Project] Failed to remove the navigation area. There's no area with ID {}", id);
			return false;
		}

		areas.erase(it);

		for (auto& type : s_Info.NavAgentTypes)
		{
			std::erase_if(type.AreaOverrides, [id](const AINavigation::AreaOverride& areaOverride) { return areaOverride.AreaID == id; });
		}

		return true;
	}

	bool Project::RenameNavArea(uint32_t id, const std::string& name)
	{
		if (id == AINavigation::DefaultAreaID || !IsNavAreaNameAvailable(name, id))
			return false;

		for (auto& area : s_Info.NavAreas)
		{
			if (area.ID == id)
			{
				area.Name = name;
				return true;
			}
		}

		return false;
	}

	void Project::SetNavArea(const AINavigation::Area& newArea)
	{
		for (auto& area : s_Info.NavAreas)
		{
			if (area.ID == newArea.ID)
			{
				area.DebugColor = newArea.DebugColor;
				area.Cost = newArea.Cost;
				area.bBlocked = newArea.bBlocked;
				area.Clamp();
				return;
			}
		}

		EG_CORE_ERROR("[Project] Failed to change the navigation area. There's no area with ID {}", newArea.ID);
	}

	bool Project::MoveNavArea(uint32_t id, uint32_t newIndex)
	{
		auto& areas = s_Info.NavAreas;
		auto it = std::find_if(areas.begin(), areas.end(), [id](const AINavigation::Area& area) { return area.ID == id; });
		if (it == areas.end() || id == AINavigation::DefaultAreaID)
			return false;

		// Default stays the last one
		newIndex = glm::min(newIndex, (uint32_t)areas.size() - 2u);
		const uint32_t oldIndex = (uint32_t)std::distance(areas.begin(), it);
		if (oldIndex == newIndex)
			return false;

		AINavigation::Area area = std::move(*it);
		areas.erase(it);
		areas.insert(areas.begin() + newIndex, std::move(area));
		return true;
	}

	float Project::GetNavAreaCost(uint32_t areaID, uint32_t agentTypeID)
	{
		std::span<const AINavigation::AreaOverride> overrides;
		if (const AINavigation::AgentType* type = FindNavAgentType(agentTypeID))
			overrides = type->AreaOverrides;

		const AINavigation::Area* area = AINavigation::FindAreaOrDefault(s_Info.NavAreas, areaID);
		return area ? AINavigation::ResolveAreaCost(*area, overrides) : 1.f;
	}

	bool Project::IsNavAreaBlocked(uint32_t areaID, uint32_t agentTypeID)
	{
		std::span<const AINavigation::AreaOverride> overrides;
		if (const AINavigation::AgentType* type = FindNavAgentType(agentTypeID))
			overrides = type->AreaOverrides;

		const AINavigation::Area* area = AINavigation::FindAreaOrDefault(s_Info.NavAreas, areaID);
		return area && AINavigation::ResolveAreaBlocked(*area, overrides);
	}

	bool Project::Load(const Path& filepath, ProjectInfo* outInfo)
	{
		*outInfo = {};

		YAML::Node data = YAML::Load(FileSystem::ReadText(filepath));
		auto nameNode = data["Name"];

		if (!nameNode)
		{
			EG_CORE_ERROR("Failed to load a project. Invalid format: {}", filepath);
			return false;
		}

		(*outInfo).BasePath = filepath.parent_path();
		(*outInfo).Name = nameNode.as<std::string>();
		if (auto projectVersionNode = data["Project Version"])
			(*outInfo).Version = projectVersionNode.as<glm::uvec3>();
		if (auto sceneNode = data["Game Startup Scene"])
		{
			GUID guid = sceneNode.as<GUID>();
			Ref<Asset> asset;
			if (AssetManager::Get(guid, &asset))
				(*outInfo).GameStartupScene = Cast<AssetScene>(asset);
		}
		if (auto node = data["PauseWhenMinimized"])
			(*outInfo).bPauseWhenMinimized = node.as<bool>();
		if (auto node = data["AutoThumbnail"])
			(*outInfo).bAutoThumbnail = node.as<bool>();
		LoadSplashScreenSettings(data["Splash Screen"], (*outInfo).SplashScreen);
		LoadCollisionGroups(data["CollisionGroups"], *outInfo);
		LoadUIScaleSettings(data["UIScale"], *outInfo);
		LoadNavigationSettings(data["Navigation"], *outInfo);

		return true;
	}

	const std::vector<std::string>& Project::GetSplashScreenImageExtensions()
	{
		static const std::vector<std::string> s_Extensions = { ".png", ".jpg", ".jpeg", ".bmp" };
		return s_Extensions;
	}

	SplashScreenDesc Project::MakeGameSplashScreenDesc(const GameSplashScreenSettings& settings, const std::string& projectName, const Path& baseFolder)
	{
		SplashScreenDesc desc;
		desc.Title = settings.Title.empty() ? projectName : settings.Title;
		desc.Subtitle = settings.Subtitle;
		desc.ImagePath = ResolveSplashScreenFile(baseFolder, settings.Image);
		desc.IconPath = ResolveSplashScreenFile(baseFolder, settings.Icon);
		desc.bShowTextOverImage = settings.bShowTextOverImage;
		desc.Colors = settings.Colors;
		return desc;
	}

	bool Project::LoadGameBuildSplashScreen(SplashScreenDesc* outDesc)
	{
		const Path path = Application::GetCorePath() / GetGameBuildSplashScreenRelativePath();
		if (!std::filesystem::is_regular_file(path))
			return false;

		YAML::Node data = YAML::Load(FileSystem::ReadText(path));
		const std::string projectName = data["ProjectName"] ? data["ProjectName"].as<std::string>() : std::string();

		GameSplashScreenSettings settings;
		LoadSplashScreenSettings(data["Splash Screen"], settings);
		*outDesc = MakeGameSplashScreenDesc(settings, projectName, path.parent_path()); // The files are next to it
		return true;
	}

	bool Project::IsGameBuildScriptDebuggingEnabled()
	{
		const Path path = Application::GetCorePath() / GetGameDebuggingSettingsRelativePath();
		if (!std::filesystem::is_regular_file(path))
			return false;

		try
		{
			YAML::Node data = YAML::Load(FileSystem::ReadText(path));
			if (auto node = data["ScriptDebugging"])
				return node.as<bool>();
		}
		catch (const std::exception& e)
		{
			EG_CORE_WARN("Couldn't read the game's build settings: {}. {}", path, e.what());
		}
		return false;
	}

	std::string Project::ReadProjectName(const Path& projectFile)
	{
		std::string name = Utils::AsString(projectFile.stem());
		try
		{
			YAML::Node data = YAML::Load(FileSystem::ReadText(projectFile));
			if (auto nameNode = data["Name"])
				name = nameNode.as<std::string>();
		}
		catch (const std::exception& e)
		{
			EG_CORE_WARN("Couldn't read the project's name: {}. {}", projectFile, e.what());
		}
		return name;
	}
}
