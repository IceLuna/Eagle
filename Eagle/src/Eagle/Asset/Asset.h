#pragma once

#include "Eagle/Core/DataBuffer.h"
#include "Eagle/Core/GUID.h"
#include "Eagle/Core/Serializer.h"
#include "Eagle/Renderer/RendererUtils.h"
#include "Eagle/Renderer/ParticleEmitter.h"
#include "Eagle/Physics/PhysicsMaterial.h"
#include "Eagle/Audio/Sound.h"
#include "Eagle/Audio/SoundGroup.h"
#include "Eagle/Animation/BlendSpaceUtils.h"
#include "Eagle/AI/BehaviorGraph.h"
#include "Eagle/Utils/DelaunayTriangulation.h"
#include "Eagle/Renderer/TextureCompressor.h"

namespace YAML
{
	class Node;
}

namespace Eagle
{
	class Texture2D;
	class TextureCube;
	class Material;
	struct MaterialSettings;
	class StaticMesh;
	class SkeletalMesh;
	class Audio;
	class Font;
	class Entity;
	class Scene;
	class AnimationGraph;
	class AssetAnimation;
	class SceneSequencePlayer;
	class SequenceTrack;
	class SequenceCameraTrack;
	class SequenceCameraCutTrack;
	class SequencePostProcessTrack;
	class SequenceEventTrack;
	struct SequenceEvalContext;
	struct SequenceEventWindow;
	struct SequenceEvent;
	struct SkeletalMeshAnimation;
	struct SkeletalMeshSettings;
	struct AnimationSettings;

	// Note: don't change the order. It's saved in an asset as a number
	enum class AssetType : uint16_t
	{
		None,
		Texture2D,
		TextureCube,
		StaticMesh,
		SkeletalMesh,
		Audio,
		SoundGroup,
		Font,
		Material,
		PhysicsMaterial,
		Entity,
		Scene,
		Animation,
		AnimationGraph,
		ParticleSystem,
		AnimationBlendSpace,
		BehaviorGraph,
		SceneSequence,
	};

	enum class AssetTexture2DFormat
	{
		RGBA8,
		RGB8,
		RG8,
		R8,

		Default = RGBA8
	};

	enum class AssetTextureCubeFormat
	{
		RGBA32,
		RGBA16,
		R11G11B10,

		Default = R11G11B10
	};

	inline constexpr uint32_t AssetTextureFormatToChannels(AssetTexture2DFormat format, TextureCompressor::Quality compression)
	{
		using Format = AssetTexture2DFormat;

		const bool bCompressed = compression != TextureCompressor::Quality::Disabled;
		switch (format)
		{
			case Format::RGBA8: return 4u;
			// Still 4 since VK doesn't support raw RGB8 textures. But when compressed, it matters
			case Format::RGB8: return bCompressed ? 3u : 4u;
			case Format::RG8: return 2u;
			case Format::R8: return 1u;
		}

		EG_CORE_ASSERT(!"Invalid format");
		return 4;
	}

	inline constexpr AssetTexture2DFormat ChannelsToAssetTexture2DFormat(uint32_t channels)
	{
		switch (channels)
		{
		case 1:
			return AssetTexture2DFormat::R8;
		case 2:
			return AssetTexture2DFormat::RG8;
		case 3:
			return AssetTexture2DFormat::RGB8;
		case 4:
			return AssetTexture2DFormat::RGBA8;
		}

		EG_CORE_ASSERT(!"Invalid format");
		return AssetTexture2DFormat::RGBA8;
	}

	inline constexpr ImageFormat AssetTextureFormatToImageFormat(AssetTexture2DFormat format)
	{
		using Format = AssetTexture2DFormat;
		switch (format)
		{
		case Format::RGBA8: return ImageFormat::R8G8B8A8_UNorm;
		case Format::RGB8: return ImageFormat::R8G8B8A8_UNorm;
		case Format::RG8: return ImageFormat::R8G8_UNorm;
		case Format::R8: return ImageFormat::R8_UNorm;
		}

		EG_CORE_ASSERT(!"Invalid format");
		return ImageFormat::Unknown;
	}

	inline constexpr uint32_t AssetTextureFormatToChannels(AssetTextureCubeFormat format)
	{
		using Format = AssetTextureCubeFormat;
		switch (format)
		{
		case Format::RGBA32:
		case Format::RGBA16: return 4u;

		case Format::R11G11B10: return 3u;
		}

		EG_CORE_ASSERT(!"Invalid format");
		return 4;
	}

	inline constexpr ImageFormat AssetTextureFormatToImageFormat(AssetTextureCubeFormat format)
	{
		using Format = AssetTextureCubeFormat;
		switch (format)
		{
		case Format::RGBA32: return ImageFormat::R32G32B32A32_Float;
		case Format::RGBA16: return ImageFormat::R16G16B16A16_Float;

		case Format::R11G11B10: return ImageFormat::R11G11B10_Float;
		}

		EG_CORE_ASSERT(!"Invalid format");
		return ImageFormat::Unknown;
	}

	inline constexpr const char* GetAssetDragDropCellTag(AssetType format)
	{
		switch (format)
		{
		case AssetType::Texture2D:
			return "TEXTURE_CELL";
		case AssetType::TextureCube:
			return "TEXTURE_CUBE_CELL";
		case AssetType::StaticMesh:
			return "STATIC_MESH_CELL";
		case AssetType::SkeletalMesh:
			return "SKELETAL_MESH_CELL";
		case AssetType::Audio:
			return "SOUND_CELL";
		case AssetType::SoundGroup:
			return "SOUND_GROUP_CELL";
		case AssetType::Font:
			return "FONT_CELL";
		case AssetType::Material:
			return "MATERIAL_CELL";
		case AssetType::PhysicsMaterial:
			return "PHYSICS_MATERIAL_CELL";
		case AssetType::Entity:
			return "ENTITY_CELL";
		case AssetType::Scene:
			return "SCENE_CELL";
		case AssetType::Animation:
			return "ANIMATION_CELL";
		case AssetType::AnimationGraph:
			return "ANIMATION_GRAPH_CELL";
		case AssetType::ParticleSystem:
			return "PARTICLE_SYSTEM_CELL";
		case AssetType::AnimationBlendSpace:
			return "ANIMATION_BLENDSPACE_CELL";
		case AssetType::BehaviorGraph:
			return "BEHAVIOR_GRAPH_CELL";
		case AssetType::SceneSequence:
			return "SCENE_SEQUENCE_CELL";
		default:
			EG_CORE_ASSERT(false);
			return "INVALID_CELL";
		}
	}

	class Asset : public std::enable_shared_from_this<Asset>
	{
	public:
		virtual ~Asset() = default;

		const Path& GetPath() const { return m_Path; }
		const Path& GetPathToRaw() const { return m_PathToRaw; }
		GUID GetGUID() const { return m_GUID; }
		AssetType GetAssetType() const { return m_Type; }
		const ScopedDataBuffer& GetRawData() const { return m_RawData; }

		void SetPathToRaw(const Path& path)
		{
			m_PathToRaw = path;
		}
		void SetDirty(bool dirty) { bDirty = dirty; }
		bool IsDirty() const { return bDirty; }

		bool IsAlwaysIncludedInGameBuilds() const { return bAlwaysIncludeInGameBuilds; }
		void SetAlwaysIncludedInGameBuilds(bool bAlwaysInclude)
		{
			if (bAlwaysIncludeInGameBuilds == bAlwaysInclude)
				return;

			bAlwaysIncludeInGameBuilds = bAlwaysInclude;
			SetDirty(true);
		}

		void AddOnAssetModifiedCallback(const GUID& id, const std::function<void()>& func);
		void RemoveOnAssetModifiedCallback(const GUID& id)
		{
			std::scoped_lock lock(m_Mutex);
			m_Callbacks.erase(id);
		}

		virtual Asset& operator=(Asset&& other) noexcept
		{
			if (this == &other)
				return *this;

			m_Path = std::move(other.m_Path);
			m_PathToRaw = std::move(other.m_PathToRaw);
			m_GUID = std::move(other.m_GUID);
			m_Type = std::move(other.m_Type);
			m_RawData = std::move(other.m_RawData);
			bAlwaysIncludeInGameBuilds = other.bAlwaysIncludeInGameBuilds;
			other.m_GUID = GUID(0, 0);

			return *this;
		}

		void OnModified();

		// This function can be used if you don't care about the asset type and you just want to load it
		// @path. Path to an `.egasset` file
		static Ref<Asset> Create(const Path& path);

		// Same as above, but uses `data` instead of reading it from `path`.
		// Here `path` is used just as a metadata
		static Ref<Asset> Create(const DataBuffer& data, const Path& path);
		static Ref<Asset> Create(const ScopedDataBuffer& data, const Path& path) { return Asset::Create(data.GetDataBuffer(), path); }

		static void Save(const Ref<Asset>& asset);

		// @bReloadRawData. When set to true, raw data will be reloaded (for example, from the original .png file)
		static void Reload(const Ref<Asset>& asset, bool bReloadRawData);

		static const char* GetExtension() { return ".egasset"; }

		static constexpr AssetType GetAssetType_Static() { return AssetType::None; }

	protected:
		Asset(const Path& path, const Path& pathToRaw, AssetType type, GUID guid, bool bAlwaysIncludeInGameBuilds, const DataBuffer& rawData);

	protected:
		std::mutex m_Mutex;
		ankerl::unordered_dense::map<GUID, std::function<void()>> m_Callbacks;
		Path m_Path;
		Path m_PathToRaw;
		GUID m_GUID;
		AssetType m_Type = AssetType::None;
		ScopedDataBuffer m_RawData;
		bool bDirty = false; // Used for indication in UI that this assets needs to be saved
		bool bAlwaysIncludeInGameBuilds = false;

		friend class AssetManager;
	};

	class AssetTexture2D : public Asset
	{
	public:
		struct Settings
		{
			AssetTexture2DFormat Format = AssetTexture2DFormat::Default;
			TextureCompressor::Quality Compression = TextureCompressor::Quality::Medium;
			uint32_t MipsCount = 1; // 1 means no mips, just the original
			float Anisotropy = 1.f;
			FilterMode Filter = FilterMode::Bilinear;
			AddressMode Address = AddressMode::Wrap;
			bool bNormalMap = false; // Currently, only affects compressed textures

			bool operator==(const Settings& other) const = default;
		};

		// GetSettings()` returns what was actually applied. the mips count is limited by the size of the texture,
		// the anisotropy is limited by the hardware, and the compression is disabled if it fails
		void SetSettings(const Settings& settings);
		const Settings& GetSettings() const { return m_Settings; }

		void SetCompression(TextureCompressor::Quality compression, uint32_t mipsCount);
		void SetIsNormalMap(bool bNormalMap);
		void SetFormat(AssetTexture2DFormat format);
		void SetMipsCount(uint32_t mipsCount);
		void SetAnisotropy(float anisotropy);
		void SetFilterMode(FilterMode filterMode);
		void SetAddressMode(AddressMode addressMode);

		const std::vector<ScopedDataBuffer>& GetCompressedDataPerMip() const { return m_CompressedDataPerMip; }
		const Ref<Texture2D>& GetTexture() const { return m_Texture; }
		AssetTexture2DFormat GetFormat() const { return m_Settings.Format; }
		TextureCompressor::Quality GetCompressionQuality() const { return m_Settings.Compression; }
		bool IsCompressed() const { return m_Settings.Compression != TextureCompressor::Quality::Disabled; }
		bool IsNormalMap() const { return m_Settings.bNormalMap; }
		uint32_t GetMipsCount() const { return m_Settings.MipsCount; }
		float GetAnisotropy() const { return m_Settings.Anisotropy; }
		FilterMode GetFilterMode() const { return m_Settings.Filter; }
		AddressMode GetAddressMode() const { return m_Settings.Address; }

		AssetTexture2D& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));
				
			AssetTexture2D&& textureAsset = (AssetTexture2D&&)other;
			m_CompressedDataPerMip = std::move(textureAsset.m_CompressedDataPerMip);
			m_Texture = std::move(textureAsset.m_Texture);
			m_Settings = std::move(textureAsset.m_Settings);

			return *this;
		}

		static constexpr AssetType GetAssetType_Static() { return AssetType::Texture2D; }

	protected:
		AssetTexture2D(const Path& path, const Path& pathToRaw, GUID guid, bool bAlwaysIncludeInGameBuilds, const DataBuffer& rawData, std::vector<ScopedDataBuffer>&& compressedDataPerMip,
			const Ref<Texture2D>& texture, AssetTexture2DFormat format, TextureCompressor::Quality compression, bool bNormalMap);

		void UpdateTextureData_Internal(uint32_t mipsCount);

	private:
		std::vector<ScopedDataBuffer> m_CompressedDataPerMip;
		Ref<Texture2D> m_Texture;
		Settings m_Settings;
	};

	class AssetTextureCube : public Asset
	{
	public:
		struct Settings
		{
			AssetTextureCubeFormat Format = AssetTextureCubeFormat::Default;
			uint32_t LayerSize = 0; // Resolution of a cube side
			uint32_t PrefilterSize = 0; // The quality of IBL reflection
			bool bCompressed = false;

			bool operator==(const Settings& other) const = default;
		};

		static constexpr uint32_t MinCubeSize = 16;
		static constexpr uint32_t MaxCubeSize = 4096;

		// The largest side of a cube, generated from an equirectangular image of `sourceSize`, that still adds detail. It's a multiple of 16
		static uint32_t GetMaxUsefulLayerSize(glm::uvec2 sourceSize);

		// Rounds `size` to the nearest multiple of 16, and clamps it to [MinCubeSize, maxSize]
		static uint32_t SnapCubeSize(uint32_t size, uint32_t maxSize);

		// Returns false if the format or compression couldn't be changed because the texture data couldn't be loaded
		bool SetSettings(const Settings& settings);
		const Settings& GetSettings() const { return m_Settings; }

		void SetLayerSize(uint32_t layerSize);
		void SetPrefilterSize(uint32_t prefilter);
		bool SetFormat(AssetTextureCubeFormat format);
		bool SetCompressed(bool bCompress);

		const Ref<TextureCube>& GetTexture() const { return m_Texture; }
		AssetTextureCubeFormat GetFormat() const { return m_Settings.Format; }
		uint32_t GetLayerSize() const { return m_Settings.LayerSize; }
		uint32_t GetPrefilterSize() const { return m_Settings.PrefilterSize; }
		bool IsCompressed() const { return m_Settings.bCompressed; }

		AssetTextureCube& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetTextureCube&& textureAsset = (AssetTextureCube&&)other;
			m_Texture = std::move(textureAsset.m_Texture);
			m_Settings = std::move(textureAsset.m_Settings);

			return *this;
		}

		static constexpr AssetType GetAssetType_Static() { return AssetType::TextureCube; }

	protected:
		AssetTextureCube(const Path& path, const Path& pathToRaw, GUID guid, bool bAlwaysIncludeInGameBuilds, const DataBuffer& rawData, const Ref<TextureCube>& texture, AssetTextureCubeFormat format);

	private:
		Ref<TextureCube> m_Texture;
		Settings m_Settings;
	};

	class AssetBaseMesh : public Asset
	{
	public:
		// Describes which mesh(es), inside the raw file at `GetPathToRaw()`, this asset represents.
		// True: this asset is every mesh in the file merged together.
		// False: this asset represents a single specific mesh; `GetSourceMeshName()`/`GetSourceMeshIndex()` identify it.
		// This is required to reload the asset correctly, since the raw file can contain multiple meshes.
		bool IsCombinedMesh() const { return bCombinedMesh; }
		const std::string& GetSourceMeshName() const { return m_SourceMeshName; }
		uint32_t GetSourceMeshIndex() const { return m_SourceMeshIndex; }

		// Only used when `IsCombinedMesh()` is `false`. True if this mesh's original in-file location was
		// reset on import. Needed so a raw-reload doesn't silently put the mesh back at its original, non-zero location.
		bool WasLocationReset() const { return bLocationReset; }

		void SetSourceMeshData(bool bCombined, const std::string& sourceMeshName, uint32_t sourceMeshIndex, bool bWasLocationReset)
		{
			bCombinedMesh = bCombined;
			m_SourceMeshName = sourceMeshName;
			m_SourceMeshIndex = sourceMeshIndex;
			bLocationReset = bWasLocationReset;
		}

	protected:
		AssetBaseMesh(const Path& path, const Path& pathToRaw, AssetType type, GUID guid, bool bAlwaysIncludeInGameBuilds, const DataBuffer& rawData)
			: Asset(path, pathToRaw, type, guid, bAlwaysIncludeInGameBuilds, rawData) {}

	private:
		bool bCombinedMesh = true;
		bool bLocationReset = false;
		std::string m_SourceMeshName;
		uint32_t m_SourceMeshIndex = 0;
	};

	class AssetStaticMesh : public AssetBaseMesh
	{
	public:
		struct Settings
		{
			std::vector<Ref<AssetMaterial>> Materials;

			size_t GetMemoryUsage() const { return sizeof(*this) + Materials.capacity() * sizeof(Ref<AssetMaterial>); }
			bool operator==(const Settings& other) const = default;
		};

		~AssetStaticMesh();

		Settings GetSettings() const;
		void SetSettings(const Settings& settings);

		void SetMesh(const Ref<StaticMesh>& mesh);
		const Ref<StaticMesh>& GetMesh() const { return m_Mesh; }

		AssetStaticMesh& operator=(Asset&& other) noexcept override;

		static constexpr AssetType GetAssetType_Static() { return AssetType::StaticMesh; }

	protected:
		AssetStaticMesh(const Path& path, const Path& pathToRaw, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<StaticMesh>& mesh)
			: AssetBaseMesh(path, pathToRaw, AssetType::StaticMesh, guid, bAlwaysIncludeInGameBuilds, {}), m_Mesh(mesh)
		{
			AddOnMaterialPropertyModifiedCallback();
		}

		void AddOnMaterialPropertyModifiedCallback();

	private:
		Ref<StaticMesh> m_Mesh;
	};

	class AssetSkeletalMesh : public AssetBaseMesh
	{
	public:
		using Settings = SkeletalMeshSettings;

		~AssetSkeletalMesh();

		Settings GetSettings() const;
		void SetSettings(const Settings& settings);

		void SetMesh(const Ref<SkeletalMesh>& mesh);
		const Ref<SkeletalMesh>& GetMesh() const { return m_Mesh; }

		AssetSkeletalMesh& operator=(Asset&& other) noexcept override;

		static constexpr AssetType GetAssetType_Static() { return AssetType::SkeletalMesh; }

	protected:
		AssetSkeletalMesh(const Path& path, const Path& pathToRaw, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<SkeletalMesh>& mesh)
			: AssetBaseMesh(path, pathToRaw, AssetType::SkeletalMesh, guid, bAlwaysIncludeInGameBuilds, {}), m_Mesh(mesh)
		{
			AddOnMaterialPropertyModifiedCallback();
		}

		void AddOnMaterialPropertyModifiedCallback();

	private:
		Ref<SkeletalMesh> m_Mesh;
	};

	class AssetSoundGroup : public Asset
	{
	public:
		using Settings = SoundGroupSettings;

		const Settings& GetSettings() const { return m_SoundGroup->GetSettings(); }
		void SetSettings(const Settings& settings) { m_SoundGroup->SetSettings(settings); }

		const Ref<SoundGroup>& GetSoundGroup() const { return m_SoundGroup; }

		AssetSoundGroup& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetSoundGroup&& soundAsset = (AssetSoundGroup&&)other;
			m_SoundGroup = std::move(soundAsset.m_SoundGroup);

			return *this;
		}

		static constexpr AssetType GetAssetType_Static() { return AssetType::SoundGroup; }

	protected:
		AssetSoundGroup(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<SoundGroup>& group)
			: Asset(path, {}, AssetType::SoundGroup, guid, bAlwaysIncludeInGameBuilds, {}), m_SoundGroup(group) {}

	private:
		Ref<SoundGroup> m_SoundGroup;
	};

	class AssetAudio : public Asset
	{
	public:
		struct Settings
		{
			Ref<AssetSoundGroup> SoundGroup;
			AudioSettings Audio;

			bool operator==(const Settings& other) const = default;
		};

		Settings GetSettings() const { return { m_SoundGroup, m_Audio->GetSettings() }; }
		void SetSettings(const Settings& settings);

		const Ref<Audio>& GetAudio() const { return m_Audio; }
		const Ref<AssetSoundGroup>& GetSoundGroupAsset() const { return m_SoundGroup; }

		void SetSoundGroupAsset(const Ref<AssetSoundGroup>& soundGroup);

		AssetAudio& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetAudio&& soundAsset = (AssetAudio&&)other;
			m_Audio = std::move(soundAsset.m_Audio);
			m_SoundGroup = std::move(soundAsset.m_SoundGroup);

			return *this;
		}

		static constexpr AssetType GetAssetType_Static() { return AssetType::Audio; }

	protected:
		AssetAudio(const Path& path, const Path& pathToRaw, GUID guid, bool bAlwaysIncludeInGameBuilds, const DataBuffer& rawData, const Ref<Audio>& audio, const Ref<AssetSoundGroup>& soundGroup)
			: Asset(path, pathToRaw, AssetType::Audio, guid, bAlwaysIncludeInGameBuilds, rawData), m_Audio(audio)
		{
			SetSoundGroupAsset(soundGroup);
		}

	private:
		Ref<Audio> m_Audio;
		Ref<AssetSoundGroup> m_SoundGroup;
	};

	class AssetFont : public Asset
	{
	public:
		const Ref<Font>& GetFont() const { return m_Font; }

		AssetFont& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetFont&& fontAsset = (AssetFont&&)other;
			m_Font = std::move(fontAsset.m_Font);

			return *this;
		}

		static constexpr AssetType GetAssetType_Static() { return AssetType::Font; }

	protected:
		AssetFont(const Path& path, const Path& pathToRaw, GUID guid, bool bAlwaysIncludeInGameBuilds, const DataBuffer& rawData, const Ref<Font>& font)
			: Asset(path, pathToRaw, AssetType::Font, guid, bAlwaysIncludeInGameBuilds, rawData), m_Font(font) {}

	private:
		Ref<Font> m_Font;
	};

	class AssetMaterial : public Asset
	{
	public:
		using Settings = MaterialSettings;

		const Settings& GetSettings() const;
		void SetSettings(const Settings& settings);

		const Ref<Material>& GetMaterial() const { return m_Material; }
		void SetMaterial(const Ref<Material>& material)
		{
			m_Material = material;
			OnModified();
			SetDirty(true);
		}

		AssetMaterial& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetMaterial&& materialAsset = (AssetMaterial&&)other;
			m_Material = std::move(materialAsset.m_Material);

			return *this;
		}

		static Ref<AssetMaterial> Create(const Ref<Material>& material); // Used to create runtime simulation assets using C#

		static constexpr AssetType GetAssetType_Static() { return AssetType::Material; }

	protected:
		AssetMaterial(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<Material>& material)
			: Asset(path, {}, AssetType::Material, guid, bAlwaysIncludeInGameBuilds, {}), m_Material(material) {}

	private:
		Ref<Material> m_Material;
	};

	class AssetPhysicsMaterial : public Asset
	{
	public:
		using Settings = PhysicsMaterialSettings;

		const Settings& GetSettings() const { return m_Material->GetSettings(); }
		void SetSettings(const Settings& settings) { m_Material->SetSettings(settings); }

		void SetMaterial(const Ref<PhysicsMaterial>& material)
		{
			m_Material = material;
			OnModified();
			SetDirty(true);
		}

		const Ref<PhysicsMaterial>& GetMaterial() const { return m_Material; }

		AssetPhysicsMaterial& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetPhysicsMaterial&& materialAsset = (AssetPhysicsMaterial&&)other;
			m_Material = std::move(materialAsset.m_Material);

			return *this;
		}

		static Ref<AssetPhysicsMaterial> Create(const Ref<PhysicsMaterial>& material); // Used to create runtime simulation assets using C#

		static constexpr AssetType GetAssetType_Static() { return AssetType::PhysicsMaterial; }

	protected:
		AssetPhysicsMaterial(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<PhysicsMaterial>& material)
			: Asset(path, {}, AssetType::PhysicsMaterial, guid, bAlwaysIncludeInGameBuilds, {}), m_Material(material) {}

	private:
		Ref<PhysicsMaterial> m_Material;
	};

	class AssetEntity : public Asset
	{
	public:
		const Ref<Entity>& GetEntity() const { return m_Entity; }

		AssetEntity& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetEntity&& entityAsset = (AssetEntity&&)other;
			m_Entity = std::move(entityAsset.m_Entity);

			return *this;
		}

		// Invalidates collision groups of all asset entities
		static void InvalidateCollisionGroups(uint32_t validMasks);

		static void OnNavAgentTypesChanged();
		static void OnNavAreasChanged();

		// Creates an entity asset from a given entity
		static Ref<AssetEntity> Create(const Path& saveTo, const std::string& filename, Entity entity);

		static Entity CreateEntity(GUID guid);
		static const Ref<Scene>& GetScene() { return s_EntityAssetsScene; } // For internal deserialization use

		static constexpr AssetType GetAssetType_Static() { return AssetType::Entity; }

	protected:
		AssetEntity(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<Entity>& entity)
			: Asset(path, {}, AssetType::Entity, guid, bAlwaysIncludeInGameBuilds, {}), m_Entity(entity) {}

	private:
		Ref<Entity> m_Entity;
		static Ref<Scene> s_EntityAssetsScene;

		friend class AssetManager;
	};

	class AssetScene : public Asset
	{
	public:
		static constexpr AssetType GetAssetType_Static() { return AssetType::Scene; }

	protected:
		AssetScene(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds)
			: Asset(path, {}, AssetType::Scene, guid, bAlwaysIncludeInGameBuilds, {}) {}
	};

	class AssetAnimation : public Asset
	{
	public:
		using Settings = AnimationSettings;

		const Settings& GetSettings() const;
		void SetSettings(const Settings& settings);

		const Ref<AssetSkeletalMesh>& GetSkeletal() const { return m_Skeletal; }
		const Ref<SkeletalMeshAnimation>& GetAnimation() const { return m_Animation; }
		uint32_t GetAnimationIndex() const { return m_AnimIndex; }

		AssetAnimation& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetAnimation&& animAsset = (AssetAnimation&&)other;
			m_Skeletal = std::move(animAsset.m_Skeletal);
			m_Animation = std::move(animAsset.m_Animation);
			m_AnimIndex = std::move(animAsset.m_AnimIndex);

			return *this;
		}

		static constexpr AssetType GetAssetType_Static() { return AssetType::Animation; }

	protected:
		AssetAnimation(const Path& path, const Path& pathToRaw, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<SkeletalMeshAnimation>& anim, const Ref<AssetSkeletalMesh>& skeletal, uint32_t animIndex)
			: Asset(path, pathToRaw, AssetType::Animation, guid, bAlwaysIncludeInGameBuilds, {}), m_Animation(anim), m_Skeletal(skeletal), m_AnimIndex(animIndex) {}

	private:
		Ref<AssetSkeletalMesh> m_Skeletal; // Ref skeletal that was used to create the animation
		Ref<SkeletalMeshAnimation> m_Animation;
		uint32_t m_AnimIndex = 0u; // Index of an animation in the file (file can contain multiple animations)
	};

	class AssetAnimationGraph : public Asset
	{
	public:
		void SetSerializationData(const GraphEditorSerializationData& data)
		{
			m_Data = data;
			SetDirty(true);
		}

		void Compile();

		const Ref<AnimationGraph>& GetGraph() const { return m_Graph; }
		const GraphEditorSerializationData& GetSerializationData() const { return m_Data; }

		AssetAnimationGraph& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetAnimationGraph&& animAsset = (AssetAnimationGraph&&)other;
			m_Graph = std::move(animAsset.m_Graph);
			m_Data = std::move(animAsset.m_Data);

			return *this;
		}

		static constexpr AssetType GetAssetType_Static() { return AssetType::AnimationGraph; }

	protected:
		AssetAnimationGraph(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<AnimationGraph>& graph, const GraphEditorSerializationData& data)
			: Asset(path, {}, AssetType::AnimationGraph, guid, bAlwaysIncludeInGameBuilds, {}), m_Graph(graph), m_Data(data) {}

	private:
		Ref<AnimationGraph> m_Graph;
		GraphEditorSerializationData m_Data;
	};

	class AssetParticleSystem : public Asset
	{
	public:
		void SetEmitters(const std::vector<ParticleEmitter>& emitters);
		void SetEmitters(std::vector<ParticleEmitter>&& emitters);

		const std::vector<ParticleEmitter>& GetEmitters() const { return m_Emitters; }

		AssetParticleSystem& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetParticleSystem&& psAsset = (AssetParticleSystem&&)other;
			m_Emitters = std::move(psAsset.m_Emitters);

			return *this;
		}

		static Ref<AssetParticleSystem> Create(); // Used to create runtime simulation assets using C#
		static Ref<AssetParticleSystem> Copy(const Ref<AssetParticleSystem>& asset);

		static constexpr AssetType GetAssetType_Static() { return AssetType::ParticleSystem; }

	protected:
		AssetParticleSystem(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, const std::vector<ParticleEmitter>& emitters)
			: Asset(path, {}, AssetType::ParticleSystem, guid, bAlwaysIncludeInGameBuilds, {}), m_Emitters(emitters) {}

	private:
		std::vector<ParticleEmitter> m_Emitters;
	};

	class AssetAnimationBlendSpace : public Asset
	{
	public:
		struct Settings
		{
			std::vector<BlendSpaceVertex> Points;
			BlendSpaceAxisSettings Horizontal;
			BlendSpaceAxisSettings Vertical;
			BlendSpaceEventsTriggerMode EventsTriggerMode = BlendSpaceEventsTriggerMode::HighestWeightedAnimation;
			float BlendTime = 0.1f; // The time it takes to transition to new X/Y values
			float WeightSpeed = 0.f;
			bool bSync = true;
			bool bUseShortestBlendPath = true;

			size_t GetMemoryUsage() const
			{
				return sizeof(*this) + Points.capacity() * sizeof(BlendSpaceVertex) + Horizontal.Name.capacity() + Vertical.Name.capacity();
			}

			bool operator==(const Settings& other) const = default;
		};

		AssetAnimationBlendSpace& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetAnimationBlendSpace&& asset = (AssetAnimationBlendSpace&&)other;
			m_SkeletalMesh = std::move(asset.m_SkeletalMesh);
			m_Settings = std::move(asset.m_Settings);
			m_Triangulation = std::move(asset.m_Triangulation);

			return *this;
		}

		const Ref<AssetSkeletalMesh>& GetSkeletalMesh() const { return m_SkeletalMesh; }

		void SetSettings(const Settings& settings);
		const Settings& GetSettings() const { return m_Settings; }

		void SetPointsData(const std::vector<BlendSpaceVertex>& pointsData);
		const std::vector<BlendSpaceVertex>& GetPointsData() const { return m_Settings.Points; }

		const std::vector<Delaunay::Triangle>& GetTriangulation() const { return m_Triangulation; }

		void SetAxes(const BlendSpaceAxisSettings& horAxis, const BlendSpaceAxisSettings& verAxis)
		{
			m_Settings.Horizontal = horAxis;
			m_Settings.Vertical = verAxis;
			SetPointsData(m_Settings.Points);
		}

		void SetHorizontalAxis(const BlendSpaceAxisSettings& horAxis)
		{
			m_Settings.Horizontal = horAxis;
			SetPointsData(m_Settings.Points);
		}
		const BlendSpaceAxisSettings& GetHorizontalAxis() const { return m_Settings.Horizontal; }

		void SetVerticalAxis(const BlendSpaceAxisSettings& verAxis)
		{
			m_Settings.Vertical = verAxis;
			SetPointsData(m_Settings.Points);
		}
		const BlendSpaceAxisSettings& GetVerticalAxis() const { return m_Settings.Vertical; }

		void SetEventsTriggerMode(BlendSpaceEventsTriggerMode mode) { m_Settings.EventsTriggerMode = mode; }
		BlendSpaceEventsTriggerMode GetEventsTriggerMode() const { return m_Settings.EventsTriggerMode; }

		// The time it takes to transition to new X/Y values
		void SetBlendTime(float blendTime) { m_Settings.BlendTime = blendTime; }
		float GetBlendTime() const { return m_Settings.BlendTime; }

		// If it's greater than 0, the weight of each animation changes by at most this much per second (2 - from 0 to 1 in half a second),
		// instead of X/Y moving to new values over the blend time. When X/Y jump (for example, the direction from 0 to 180),
		// the animations fade from the old ones to the new ones, without the ones in between.
		// 0 - the blend time is used
		void SetWeightSpeed(float weightSpeed) { m_Settings.WeightSpeed = glm::max(weightSpeed, 0.f); }
		float GetWeightSpeed() const { return m_Settings.WeightSpeed; }

		// When animations have different durations, they might blend in a weird way.
		// To help to fix it, enable sync. When it's enabled, highest weighted animation will lead others.
		// Meaning, if it's at 25% of its duration, other animations will also be at 25% of their durations.
		// When it resets to 0 (loops back), other animations also reset to 0. 
		void SetSyncEnabled(bool bEnabled) { m_Settings.bSync = bEnabled; }
		bool IsSyncEnabled() const { return m_Settings.bSync; }

		// When enabled, the system will blend using the shortest path to the target.
		// For example, if X-axis is [-100; 100], and input has changed from `-99` to `99`, instead of blending all the way from `-99` to `99`,
		// it'll blend from `-99` to `-100`, flip over to `100` and blend from `100` to `99`. So, the blend length is only `2` units, instead of `198`.
		void SetUseShortestBlendPath(bool bEnabled) { m_Settings.bUseShortestBlendPath = bEnabled; }
		bool IsShortestBlendPathEnabled() const { return m_Settings.bUseShortestBlendPath; }

		static constexpr AssetType GetAssetType_Static() { return AssetType::AnimationBlendSpace; }

	protected:
		AssetAnimationBlendSpace(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, const Ref<AssetSkeletalMesh>& skeletal, const BlendSpaceAxisSettings& horAxis, const BlendSpaceAxisSettings& verAxis,
			const std::vector<BlendSpaceVertex>& points, BlendSpaceEventsTriggerMode mode)
			: Asset(path, {}, AssetType::AnimationBlendSpace, guid, bAlwaysIncludeInGameBuilds, {})
			, m_SkeletalMesh(skeletal)
		{
			m_Settings.EventsTriggerMode = mode;
			m_Settings.Horizontal = horAxis;
			m_Settings.Vertical = verAxis;
			SetPointsData_Internal(points);
		}

		void Triangulate();

		void SetPointsData_Internal(const std::vector<BlendSpaceVertex>& pointsData);

	private:
		Ref<AssetSkeletalMesh> m_SkeletalMesh;
		Settings m_Settings;
		std::vector<Delaunay::Triangle> m_Triangulation;
	};

	class AssetBehaviorGraph : public Asset
	{
	public:
		~AssetBehaviorGraph();

		AssetBehaviorGraph& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetBehaviorGraph&& asset = (AssetBehaviorGraph&&)other;
			m_Root = std::move(asset.m_Root);
			m_Data = std::move(asset.m_Data);
			RegisterCallback();

			return *this;
		}

		void SetSerializationData(const GraphEditorSerializationData& data)
		{
			m_Data = data;
			SetDirty(true);
		}

		const GraphEditorSerializationData& GetSerializationData() const { return m_Data; }

		void SetRoot(const AIBehaviorNode& root)
		{
			m_Root = root;
			SetDirty(true);
		}

		void SetRoot(AIBehaviorNode&& root)
		{
			m_Root = std::move(root);
			SetDirty(true);
		}

		const AIBehaviorNode& GetRoot() const { return m_Root; }

		bool GetClassNodeData(const GUID& id, AIBehaviorNode* outData) const;

		static constexpr AssetType GetAssetType_Static() { return AssetType::BehaviorGraph; }

	protected:
		AssetBehaviorGraph(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, AIBehaviorNode&& root, GraphEditorSerializationData&& data)
			: Asset(path, {}, AssetType::BehaviorGraph, guid, bAlwaysIncludeInGameBuilds, {}), m_Root(std::move(root)), m_Data(std::move(data))
		{
			RegisterCallback();
		}

		void RegisterCallback();

	private:
		AIBehaviorNode m_Root;
		GraphEditorSerializationData m_Data;
	};

	class AssetSceneSequence : public Asset
	{
	public:
		// The settings of the sequence itself. Tracks aren't a part of them
		struct Settings
		{
			float Duration = 5.f;
			float FrameRate = 30.f;
			bool bLooping = false;

			bool operator==(const Settings& other) const = default;
		};

		AssetSceneSequence& operator=(Asset&& other) noexcept override
		{
			if (this == &other)
				return *this;

			Asset::operator=(std::move(other));

			AssetSceneSequence&& asset = (AssetSceneSequence&&)other;
			m_Tracks = std::move(asset.m_Tracks);
			m_Settings = std::move(asset.m_Settings);
			m_CameraCutTracks = std::move(asset.m_CameraCutTracks);
			m_CameraTracks = std::move(asset.m_CameraTracks);
			m_PostProcessTracks = std::move(asset.m_PostProcessTracks);
			m_EventTracks = std::move(asset.m_EventTracks);

			return *this;
		}

		void SetTracks(std::vector<Ref<SequenceTrack>>&& tracks);
		const std::vector<Ref<SequenceTrack>>& GetTracks() const { return m_Tracks; }
		const std::vector<const SequenceCameraTrack*>& GetCameraTracks() const { return m_CameraTracks; }

		void AddTrack(const Ref<SequenceTrack>& track);
		bool RemoveTrack(const GUID& id);
		Ref<SequenceTrack> FindTrack(const GUID& id) const;

		void SetSettings(const Settings& settings);
		const Settings& GetSettings() const { return m_Settings; }

		// Length of the sequence in seconds. Playback stops (or loops) here regardless of
		// whether tracks still have keys beyond it.
		float GetDuration() const { return m_Settings.Duration; }
		void SetDuration(float duration)
		{
			Settings settings = m_Settings;
			settings.Duration = duration;
			SetSettings(settings);
		}

		float GetFrameRate() const { return m_Settings.FrameRate; }
		void SetFrameRate(float frameRate)
		{
			Settings settings = m_Settings;
			settings.FrameRate = frameRate;
			SetSettings(settings);
		}

		bool IsLooping() const { return m_Settings.bLooping; }
		void SetLooping(bool bValue)
		{
			Settings settings = m_Settings;
			settings.bLooping = bValue;
			SetSettings(settings);
		}

		// Samples every enabled track. Only the live camera track drives the camera
		void Evaluate(SequenceEvalContext& context) const;

		// The camera track the scene renders through at `time`. Null if no camera track has keys.
		// With a Camera Cuts track, its cuts decide. Otherwise it's automatic: the camera whose keyed shot
		// covers `time` (the most recently started one if several do); outside every shot, the one that
		// ended most recently holds, and before any shot starts, the first one to start is used.
		const SequenceCameraTrack* ResolveActiveCamera(float time) const;

		// Every event whose key was passed during `window`, in the order playback reached them.
		// The window comes from the player, so this is independent of how often the sequence is evaluated
		void GatherEvents(const SequenceEventWindow& window, std::vector<SequenceEvent>& outEvents) const;

		static constexpr AssetType GetAssetType_Static() { return AssetType::SceneSequence; }

	protected:
		AssetSceneSequence(const Path& path, GUID guid, bool bAlwaysIncludeInGameBuilds, std::vector<Ref<SequenceTrack>>&& tracks, float duration, float frameRate, bool bLooping);
		void SetTracks_Internal(std::vector<Ref<SequenceTrack>>&& tracks);

	private:
		std::vector<Ref<SequenceTrack>> m_Tracks;

		// Caching camera tracks to avoid iterating over all tracks to find them.
		// Required for `ResolveActiveCamera()`
		std::vector<const SequenceCameraCutTrack*> m_CameraCutTracks;
		std::vector<const SequenceCameraTrack*> m_CameraTracks;
		std::vector<const SequencePostProcessTrack*> m_PostProcessTracks;
		std::vector<const SequenceEventTrack*> m_EventTracks;

		Settings m_Settings;
	};
}
