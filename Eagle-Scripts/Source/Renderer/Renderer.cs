using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Security.Permissions;

namespace Eagle
{
    public enum MSAASamples
    {
        x2 = 2,
        x4 = 4,
        x8 = 8,
    };

    public struct GPUInfo
    {
        public string Vendor; // AMD, NVIDIA, Intel, etc...
        public string Device; // Device Name
        public string DriverVersion;
        public string ApiVersion;

        public ulong DeviceVRAM; // In bytes
        public float MaxAnisotropy;

        // Whether a compression is supported
        public bool bTextureCompressionASTC_LDR;
        public bool bTextureCompressionETC2;
        public bool bTextureCompressionBC;
    }

    // All values are in bytes
    public struct VRAMUsage
    {
        // Including what the driver pre-allocates for it
        public ulong Used;
        public ulong Total;

        // Past it, the driver may start moving memory to system RAM, which slows rendering down.
        // It's lower than `Total` when other programs use VRAM too
        public ulong Budget;

        // If true, `Used` only counts the engine's own allocations, and `Budget` is 80% of `Total`
        public bool bEstimated;
    }

    public struct RendererVertex
    {
        public Vector3 Location;
        public Color3 Color;
    }

    public struct RendererLine
    {
        public RendererVertex Start;
        public RendererVertex End;
    }

    public struct RendererTriangle
    {
        public RendererVertex V0, V1, V2;
    }

    // Which parts of an object's silhouette get outlined.
    public enum OutlineMode
    {
        VisibleOnly,
        HiddenOnly,
        DimHidden, // Outline the whole silhouette. Occluded parts are drawn with `HiddenOpacity`
        Always,    // Outline the whole silhouette.
    }

    public struct OutlineSettings
    {
        public const float MaxThickness = 16f;

        public Color4 Color;
        public OutlineMode Mode;
        public float Thickness;     // In pixels. [0; MaxThickness]
        public float HiddenOpacity; // Multiplier for occluded parts. Used only by `OutlineMode.DimHidden`

        public OutlineSettings(Color4 color, OutlineMode mode = OutlineMode.DimHidden, float thickness = 2f, float hiddenOpacity = 0.35f)
        {
            Color = color;
            Mode = mode;
            Thickness = thickness;
            HiddenOpacity = hiddenOpacity;
        }

        public static OutlineSettings Default => new OutlineSettings(new Color4(1f, 0.5f, 0f, 1f));
    }

    public enum FogEquation
    {
        Linear = 0,
        Exponential = 1,
        [UIName("Exponential squared")] Exponential2 = 2,
    }

    public enum AmbientOcclusion
    {
        None,
        SSAO,
        GTAO
    };

    public enum TonemappingMethod
    {
        Reinhard,
        Filmic,
        ACES,
        PhotoLinear,
        AgX,
        PBRNeutral, // From Khronos
        GT7, // From Gran Turismo 7
    }

    public enum AAMethod
    {
        None,
        FXAA,
        MSAA,
        TAA,
    };

    public enum TextureCompressionQuality
    {
        Disabled,
		Medium, // BC1, BC3
		High,   // BC7
	}

    public struct MSAASettings
    {
        public MSAASamples Samples;
        public float EdgeThreshold;
    };

    // Renders the depth of opaque meshes before the base pass, so that the base pass shades only the visible fragments
    public struct DepthPrepassSettings
    {
        public bool bEnable;
        public bool bIncludeMasked; // Masked meshes are alpha tested in the prepass, so that the base pass doesn't have to
    };

    public struct PhotoLinearTonemappingSettings
    {
        public float Sensitivity;
        public float ExposureTime;
        public float FStop;
    }

    public struct FilmicTonemappingSettings
    {
        public float WhitePoint;
    }

    public struct AgXTonemappingSettings
    {
        public Vector3 Slope;
        public Vector3 Power;
        public Vector3 Offset;
        public float Saturation;

        public static AgXTonemappingSettings GetDefaultLook()
        {
            AgXTonemappingSettings result = new AgXTonemappingSettings();
            GetDefaultLook_Native(out result.Slope, out result.Power, out result.Offset, out result.Saturation);
            return result;
        }

        public static AgXTonemappingSettings GetGoldenLook()
        {
            AgXTonemappingSettings result = new AgXTonemappingSettings();
            GetGoldenLook_Native(out result.Slope, out result.Power, out result.Offset, out result.Saturation);
            return result;
        }

        public static AgXTonemappingSettings GetPunchyLook()
        {
            AgXTonemappingSettings result = new AgXTonemappingSettings();
            GetPunchyLook_Native(out result.Slope, out result.Power, out result.Offset, out result.Saturation);
            return result;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetDefaultLook_Native(out Vector3 slope, out Vector3 power, out Vector3 offset, out float saturation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetGoldenLook_Native(out Vector3 slope, out Vector3 power, out Vector3 offset, out float saturation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetPunchyLook_Native(out Vector3 slope, out Vector3 power, out Vector3 offset, out float saturation);
    };

    public struct SkySettings
    {
        public Vector3 SunPos;
        public Color3 CloudsColor;
        public float SkyIntensity;
        public float CloudsIntensity;
        public float Scattering;
        public float Cirrus;
        public float Cumulus;
        public uint CumulusLayers;
        public bool bEnableCirrusClouds;
        public bool bEnableCumulusClouds;
    }

    public enum UIScaleMode
    {
        MatchWidthOrHeight, // Follows the viewport's width, its height, or a blend of them (see `UIScaleSettings.MatchWidthOrHeight`)
        Expand,             // The whole reference resolution always fits into the viewport. The viewport has extra space along one axis
        Shrink,             // The reference resolution always covers the viewport. Some of it is outside of the viewport along one axis
    }

    public struct UIScaleSettings
    {
        public Vector2 ReferenceResolution; // Text2D/Image2D sizes, offsets and font sizes are in pixels of this resolution
        public UIScaleMode Mode;

        // Only used by `UIScaleMode.MatchWidthOrHeight`
        // [0; 1] range. 0 - the scale follows the viewport's width, 1 - its height. Values in between blend them
        public float MatchWidthOrHeight;
    }

    public struct FogSettings
    {
        public Color3 Color;
        public float MinDistance;
        public float MaxDistance;
        public float Density;
        public FogEquation Equation;
        public bool bEnabled;
    }

    public struct BloomSettings
    {
        public AssetTexture2D Dirt;
        public float Threshold;
        public float Intensity;
        public float DirtIntensity;
        public float Knee;
        public bool bEnabled;
    }

    public struct SSAOSettings
    {
        public uint Samples;
        public float Radius;
        public float Bias;
    }
    
    public struct GTAOSettings
    {
        public struct QualityParams
        {
            public uint Samples;
            public uint StepsPerSample;
            public uint NumberOfBlurPasses;
        }

        public QualityParams Quality;
        public float Radius;
        public float FalloffRange;
        public bool bGenerateBentNormals;
        public bool bHalfRes;

        public static QualityParams GetLowQuality()
        {
            QualityParams result = new QualityParams();
            GetQuality_Low_Native(out result.Samples, out result.StepsPerSample, out result.NumberOfBlurPasses);
            return result;
        }

        public static QualityParams GetMediumQuality()
        {
            QualityParams result = new QualityParams();
            GetQuality_Medium_Native(out result.Samples, out result.StepsPerSample, out result.NumberOfBlurPasses);
            return result;
        }

        public static QualityParams GetHighQuality()
        {
            QualityParams result = new QualityParams();
            GetQuality_High_Native(out result.Samples, out result.StepsPerSample, out result.NumberOfBlurPasses);
            return result;
        }

        public static QualityParams GetUltraQuality()
        {
            QualityParams result = new QualityParams();
            GetQuality_Ultra_Native(out result.Samples, out result.StepsPerSample, out result.NumberOfBlurPasses);
            return result;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetQuality_Low_Native(out uint samples, out uint stepsPerSample, out uint numOfBlurPasses);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetQuality_Medium_Native(out uint samples, out uint stepsPerSample, out uint numOfBlurPasses);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetQuality_High_Native(out uint samples, out uint stepsPerSample, out uint numOfBlurPasses);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetQuality_Ultra_Native(out uint samples, out uint stepsPerSample, out uint numOfBlurPasses);
    }

    public struct VolumetricLightsSettings
    {
        public enum Resolution
        {
            Full, Half, Quarter
        };

        public Vector3 Albedo;
        public Vector3 WindDirection; // Direction in which the fog moves.
        public float Anisotropy;
        public float Density; // Extinction coefficient
        public uint Samples;
        public float MaxScatteringDistance;
        public float FogSpeed;
        public float FogScale; // World units covered by one tile of the fog noise. Bigger values make bigger fog shapes
        public Resolution EvalResolution; // Resolution at which volumetrics will be computed
        public bool bFogEnabled;
        public bool bEnabled;
    }

    public struct ShadowMapsSettings
    {
        public uint PointLightShadowMapSize;
        public uint SpotLightShadowMapSize;
        public uint[] DirLightShadowMapSizes;

        // 16-bit shadow maps instead of the default depth format (usually 32-bit, depends if GPU supports it).
        // Point & spot lights use larger near planes for precision, and casters closer than them still cast shadows
        public bool bUse16BitDepth;

        public const uint MinPointLightShadowMapSize = 64u;
        public const uint MinSpotLightShadowMapSize = 64u;
        public const uint MinDirLightShadowMapSize = 64u;
    }

    public struct ScreenSpaceShadowsSettings
    {
        // Number of shadow samples per-pixel.
        // Determines overall cost, as this value controls the length of the shadow (in pixels).
        public uint Samples;

        // Number of initial shadow samples that will produce a hard shadow, and not perform sample-averaging.
        // This trades aliasing for grounding pixels very close to the shadow caster.
        public uint HardShadowSamples;

        // Number of samples that will fade out at the end of the shadow (for a minor cost).
        public uint FadeOutSamples;

        // This is the assumed thickness of each pixel for shadow-casting, measured as a percentage of the difference in non-linear depth between the sample and FarDepthValue (1.0).
        public float SurfaceThickness;

        // Percentage threshold for determining if the difference between two depth values represents an edge, and should not perform interpolation.
        // To tune this value, set 'bDebugOutputEdgeMask' to true to visualize where edges are being detected.
        public float BilinearThreshold;

        // A contrast boost is applied to the transition in/out of shadow. Must be >= 1.0
        public float ShadowContrast;

        // If an edge is detected, the edge pixel will not contribute to the shadow.
        // If a very flat surface is being lit and rendered at an grazing angles, the edge detect may incorrectly detect multiple 'edge' pixels along that flat surface.
        // In these cases, the grazing angle of the light may subsequently produce aliasing artefacts in the shadow where these incorrect edges were detected.
        // Setting this value to true would mean that those pixels would not cast a shadow, however it can also thin out otherwise valid shadows, especially on foliage edges.
        public bool bIgnoreEdgePixels;

        // A small offset is applied to account for an imprecise depth buffer
        public bool bUsePrecisionOffset;

        // There are two modes to compute bilinear samples for shadow depth:
        // true = sampling points for pixels are offset to the wavefront shared ray, shadow depths and starting depths are the same. Can project more jagged/aliased shadow lines in some cases.
        // false = sampling points for pixels are not offset and start from pixel centers. Shadow depths are biased based on depth gradient across the current pixel bilinear sample. Has more issues in back-face / grazing areas.
        // Both modes have subtle visual differences, which may / may not exaggerate depth buffer aliasing that gets projected in to the shadow.
        public bool bBilinearSamplingOffsetMode;

        // Set to true to early-out when depth values are not within depth bounds.
        // This can dramatically reduce cost when only a small portion of the pixels need a shadow term (e.g., cull out sky pixels), however it does have some overhead (~15%) in worst-case where nothing early-outs
        public bool bUseEarlyOut;
    };

    public struct DepthOfFieldSettings
    {
        public Vector2 ApertureShape;
        public float ApertureSize;
        public float FocalLength;
        public float COCScale;
        public float MaxCOC;
    }

    public struct MotionBlurSettings
    {
        public bool bEnabled;
        public uint NumSamples;
        public float Strength;

        // If a motion vector's magnitude is lower then this value, no motion blur is applied.
        public float NoMotionBlurThreshold;

        // If a motion vector's magnitude is lower then this value, cheaper motion blur is applied.
        public float LowMotionThreshold;
        // Whether to apply cheaper motion blur. If disabled, more computationally expensive blur is applied instead.
        public bool bUseCheapOnLowMotion;
    }

    public struct AutoExposureSettings
    {
        public float MinLogLum;
        public float MaxLogLum;
        public float AdaptationSpeed;
        public float AdaptationKey;

        public bool bEnabled;
        public bool bHalfResolution;
    }

    public struct ScreenSpaceReflectionsSettings
    {
        public float VarianceThreshold; // Luminance differences between history results will trigger an additional ray if they are greater than this threshold value.
        public float DepthBufferThickness; // A bias for accepting hits. Larger values can cause streaks, lower values can cause holes.
        public float TemporalStabilityFactor; // A factor to control the accmulation of history values. Higher values reduce noise, but are more likely to exhibit ghosting artefacts.
        public float RoughnessThreshold; // Regions with a roughness value greater than this threshold won't spawn rays.
        public uint SamplesPerQuad; // The minimum number of rays per quad. Variance guided tracing can increase this up to a maximum of 4.
        public uint MaxTraversalIterations; // Caps the maximum number of lookups that are performed from the depth buffer hierarchy. Most rays should terminate after approximately 20 lookups.
        public uint MinTraversalOccupancy; // Exit the core loop early if less than this number of threads are running.
        public bool bTemporalVarianceGuidedTracing; // Controls whether a ray should be spawned on pixels where a temporal variance is detected or not.
        public bool bInfiniteMissRayLength; // Reproject reflections of rays that fall back to the environment map as infinitely far away (like the environment map), instead of as far as the ray march went. Reduces their smearing when the camera moves.
        public bool bAdaptiveDepthThickness; // Accept hits within the depth change of the hit texel itself, and fade out only hits behind it over the depth buffer thickness. Avoids holes on surfaces seen at grazing angles with a small thickness. Off: the thickness fades out all hits.
        public bool bEnabled;
    }

    public struct LensSettings
    {
        public bool bEnableChromaticAberration;
        public bool bEnableVignette;
        public bool bEnableFilmGrain;
        public float ChromaticIntensity;
        public float VignetteIntensity;
        public float FilmGrainScale;
        public float FilmGrainAmount;
        public float FilmGrainSeedUpdateRate; // every FilmGrainSeedUpdateRate seconds
    };

    public enum EmitterEmissionShapeType
    {
        Point,
        Sphere,
        [UIName("Sphere Surface")] SphereSurface,
        Box,
        [UIName("Box Surface")] BoxSurface,
        Ring,
        Mesh,
    }

    public enum EmitterCollisionModeType
    {
        None, [UIName("Destroy on Hit")] DestroyOnHit, Bounce,
	}

    public enum EmitterVelocitySpaceType
    {
        Local, // Relative to the emitter, rotates and scales with it
        World, // Independent of the emitter's rotation and scale
    }

    public struct ParticleEmitter
	{
		// ---------------- Particle properties ----------------
		public AssetTexture2D TextureAsset;

		// Values over the lifetime are curves in the editor. Scripts see their start/end values.
		// A curve authored in the editor is kept as long as a script doesn't change its start/end values
		public Color4 ColorStart;
        public Color4 ColorEnd;
		public float ColorIntensityStart;
		public float ColorIntensityEnd;
		
		public Vector3 VelocityMin;
        public Vector3 VelocityMax;

		public Vector3 VelocityCoefStart;
        public Vector3 VelocityCoefEnd;
        public EmitterVelocitySpaceType VelocitySpace; // Space of `VelocityMin/Max` and `VelocityCoefStart/End`

		public float RotationZStart;
        public float RotationZEnd;

		public Vector2 SizeStart;
		public Vector2 SizeEnd;
        public Vector2 ColliderSizeRatio; // Can be used to increase the size of a collider to prevent small and fast-moving particles from clipping through

		// In seconds
		public float LifetimeMin;
        public float LifetimeMax;

		public float BouncinessMin;
        public float BouncinessMax;

		// ---------------- Emitter properties ----------------
		public string Name;
		public Transform RelativeTransform; // Relative to the particle system
		public AABB VisibilityAABB; // If not visible by the camera, it's not rendered to improve perf
		public uint LoopCount; // 0 - infinity
		public float LoopDuration;
        public uint SpawnRate; // How many particles to spawn in a second
        public float FastForwardTo; // When the emitter is added, it starts as if it had already been running for `FastForwardTo` seconds
		public float RadialAcceleration; // If it's negative, particles will move towards the center of the emitter. If positive, they move away from the center
		public float TangentialAcceleration; // Particles will move away from the center of the emitter in a spiral way.
        public float NormalVelocityFactor; // Adds the emission shape's normal direction (scaled by this value) to the initial velocity. Always follows the emitter, regardless of `VelocitySpace`

        public EmitterEmissionShapeType EmissionShape;
        // Sphere emission shape
        public Vector3 SphereRadius;
        // Box emission shape
        public Vector3 BoxMin;
        public Vector3 BoxMax;
        // Ring emission shape
        public Vector3 RingRadius;
        public Vector3 RingThickness;
        // Mesh emission shape
        public AssetStaticMesh MeshAsset;

        public EmitterCollisionModeType CollisionMode;

        // Animation
        public UVector2 AnimationImagesNum; // Horizontal & Vertical images count
        public float AnimationSpeed;

		public bool bDestroyImmediately; // If set to true, particles will be destroyed immediately when emitter is disabled/destroyed (instead of following their lifetime)
		public bool bEmit;
		public bool bExplode; // If set to true, all particles will be emitted at once. Otherwise, they're emitted sequentially throughout the lifetime
		public bool bApplyGravity;
		public bool bAlphaBlending;
		public bool bAdditive;
        public bool bBlendAnimation;
		public bool bFaceDirection; // When set to true, particles will face the velocity direction

        public uint GetMaxSpawnRate()
        {
            return GetMaxSpawnRate_Native();
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern uint GetMaxSpawnRate_Native();
    }

    public static class Renderer
    {
        public static UInt64 GetFrameNumber()
        {
            return GetFrameNumber_Native();
        }

        public static GPUInfo GetGPUInfo()
        {
            GPUInfo info = new GPUInfo();
            GetGPUInfo_Native(out info.Vendor, out info.Device, out info.DriverVersion, out info.ApiVersion, out info.DeviceVRAM, out info.MaxAnisotropy,
                out info.bTextureCompressionASTC_LDR, out info.bTextureCompressionETC2, out info.bTextureCompressionBC);

            return info;
        }

        public static VRAMUsage GetVRAMUsage()
        {
            VRAMUsage usage = new VRAMUsage();
            GetVRAMUsage_Native(out usage.Used, out usage.Budget, out usage.Total, out usage.bEstimated);
            return usage;
        }

        public static void DrawLine(RendererLine line)
        {
            DrawLine_Native(ref line.Start.Color, ref line.End.Color, ref line.Start.Location, ref line.End.Location);
        }

        public static void DrawTriangle(RendererTriangle triangle)
        {
            DrawTriangle_Native(ref triangle.V0.Location, ref triangle.V0.Color,
                ref triangle.V1.Location, ref triangle.V1.Color,
                ref triangle.V2.Location, ref triangle.V2.Color);
        }

        public static void DrawArrow(Vector3 start, Vector3 end, Vector3 up)
        {
            DrawArrow_Native(ref start, ref end, ref up);
        }

        public static void DrawAABB(AABB aabb, Transform worldTransform)
        {
            DrawAABB_Native(ref aabb, ref worldTransform);
        }

        public static void DrawBox(AABB aabb, Transform worldTransform)
        {
            DrawBox_Native(ref aabb, ref worldTransform);
        }

        public static void DrawCone(Vector3 location, Rotator rotation, float distance, float angleRad)
        {
            DrawCone_Native(ref location, ref rotation.Rotation, distance, angleRad);
        }

        public const uint CascadesCount = 4u;

        public static void SetFogSettings(FogSettings value)
        {
            SetFogSettings_Native(ref value.Color, value.MinDistance, value.MaxDistance, value.Density, value.Equation, value.bEnabled);
        }

        public static FogSettings GetFogSettings()
        {
            GetFogSettings_Native(out Color3 color, out float minDistance, out float maxDistance, out float density, out FogEquation equation, out bool bEnabled);
            FogSettings settings = new FogSettings();
            settings.Color = color;
            settings.MinDistance = minDistance;
            settings.MaxDistance = maxDistance;
            settings.Density = density;
            settings.Equation = equation;
            settings.bEnabled = bEnabled;
            return settings;
        }

        public static void SetBloomSettings(BloomSettings value)
        {
            SetBloomSettings_Native(value.Dirt != null ? value.Dirt.GetGUID() : GUID.Null(), value.Threshold, value.Intensity, value.DirtIntensity, value.Knee, value.bEnabled);
        }

        public static BloomSettings GetBloomSettings()
        {
            GetBloomSettings_Native(out GUID dirtTexture, out float threashold, out float intensity, out float dirtIntensity, out float knee, out bool bEnabled);
            BloomSettings settings = new BloomSettings();
            settings.Dirt = dirtTexture.IsNull() ? null : new AssetTexture2D(dirtTexture);
            settings.Threshold = threashold;
            settings.Intensity = intensity;
            settings.DirtIntensity = dirtIntensity;
            settings.Knee = knee;
            settings.bEnabled = bEnabled;
            return settings;
        }

        public static void SetSSAOSettings(SSAOSettings value)
        {
            SetSSAOSettings_Native(value.Samples, value.Radius, value.Bias);
        }

        public static SSAOSettings GetSSAOSettings()
        {
            GetSSAOSettings_Native(out uint samples, out float radius, out float bias);
            SSAOSettings settings = new SSAOSettings();
            settings.Samples = samples;
            settings.Radius = radius;
            settings.Bias = bias;
            return settings;
        }

        public static void SetGTAOSettings(GTAOSettings value)
        {
            SetGTAOSettings_Native(value.Quality.Samples, value.Quality.StepsPerSample, value.Radius, value.FalloffRange, value.bGenerateBentNormals, value.bHalfRes);
        }

        public static GTAOSettings GetGTAOSettings()
        {
            GTAOSettings settings = new GTAOSettings();
            GetGTAOSettings_Native(out settings.Quality.Samples, out settings.Quality.StepsPerSample, out settings.Radius, out settings.FalloffRange, out settings.bGenerateBentNormals, out settings.bHalfRes);

            return settings;
        }

        public static void SetPhotoLinearTonemappingSettings(PhotoLinearTonemappingSettings value)
        {
            SetPhotoLinearTonemappingSettings_Native(value.Sensitivity, value.ExposureTime, value.FStop);
        }

        public static PhotoLinearTonemappingSettings GetPhotoLinearTonemappingSettings()
        {
            PhotoLinearTonemappingSettings settings = new PhotoLinearTonemappingSettings();
            GetPhotoLinearTonemappingSettings_Native(out settings.Sensitivity, out settings.ExposureTime, out settings.FStop);
            return settings;
        }

        public static void SetMSAASettings(MSAASettings value)
        {
            SetMSAASettings_Native(value.Samples, value.EdgeThreshold);
        }

        public static MSAASettings GetMSAASettings()
        {
            MSAASettings settings = new MSAASettings();
            GetMSAASettings_Native(out settings.Samples, out settings.EdgeThreshold);
            return settings;
        }

        public static void SetDepthPrepassSettings(DepthPrepassSettings value)
        {
            SetDepthPrepassSettings_Native(value.bEnable, value.bIncludeMasked);
        }

        public static DepthPrepassSettings GetDepthPrepassSettings()
        {
            DepthPrepassSettings settings = new DepthPrepassSettings();
            GetDepthPrepassSettings_Native(out settings.bEnable, out settings.bIncludeMasked);
            return settings;
        }

        public static void SetFilmicTonemappingSettings(FilmicTonemappingSettings value)
        {
            SetFilmicTonemappingSettings_Native(value.WhitePoint);
        }

        public static FilmicTonemappingSettings GetFilmicTonemappingSettings()
        {
            FilmicTonemappingSettings settings = new FilmicTonemappingSettings();
            GetFilmicTonemappingSettings_Native(out settings.WhitePoint);
            return settings;
        }

        public static void SetAgXTonemappingSettings(AgXTonemappingSettings value)
        {
            SetAgXTonemappingSettings_Native(ref value.Slope, ref value.Power, ref value.Offset, value.Saturation);
        }

        public static AgXTonemappingSettings GetAgXTonemappingSettings()
        {
            AgXTonemappingSettings settings = new AgXTonemappingSettings();
            GetAgXTonemappingSettings_Native(out settings.Slope, out settings.Power, out settings.Offset, out settings.Saturation);
            return settings;
        }

        public static void SetCubemap(AssetTextureCube cubemap)
        {
            SetSkybox_Native(cubemap == null ? GUID.Null() : cubemap.GetGUID());
        }

        public static AssetTextureCube GetCubemap()
        {
            GUID id = GetSkybox_Native();
            return id.IsNull() ? null : new AssetTextureCube(id);
        }

        public static void SetCubemapIntensity(float intensity)
        {
            SetCubemapIntensity_Native(intensity);
        }

        public static float GetCubemapIntensity()
        {
            return GetCubemapIntensity_Native();
        }

        public static void SetSkySettings(SkySettings value)
        {
            SetSkySettings_Native(ref value.SunPos, ref value.CloudsColor, value.SkyIntensity, value.CloudsIntensity, value.Scattering, value.Cirrus, value.Cumulus, value.CumulusLayers, value.bEnableCirrusClouds, value.bEnableCumulusClouds);
        }

        public static SkySettings GetSkySettings()
        {
            GetSkySettings_Native(out Vector3 sunPos, out Color3 cloudsColor, out float skyIntensity, out float cloudsIntensity, out float scattering, out float cirrus, out float cumulus, out uint cumulusLayers, out bool bCirrus, out bool bCumulus);

            SkySettings settings = new SkySettings();
            settings.SunPos = sunPos;
            settings.CloudsColor = cloudsColor;
            settings.SkyIntensity = skyIntensity;
            settings.CloudsIntensity = cloudsIntensity;
            settings.Scattering = scattering;
            settings.Cirrus = cirrus;
            settings.Cumulus = cumulus;
            settings.CumulusLayers = cumulusLayers;
            settings.bEnableCirrusClouds = bCirrus;
            settings.bEnableCumulusClouds = bCumulus;
            return settings;
        }

        public static void SetVolumetricLightsSettings(VolumetricLightsSettings value)
        {
            SetVolumetricLightsSettings_Native(ref value.Albedo, value.Anisotropy, value.Density, value.Samples, value.MaxScatteringDistance, value.FogSpeed, value.FogScale, ref value.WindDirection, value.bFogEnabled, value.EvalResolution, value.bEnabled);
        }

        public static VolumetricLightsSettings GetVolumetricLightsSettings()
        {
            GetVolumetricLightsSettings_Native(out Vector3 albedo, out float anisotropy, out float density, out uint samples, out float maxScatteringDistance, out float fogSpeed, out float fogScale, out Vector3 windDir, out bool bFogEnabled,
                out VolumetricLightsSettings.Resolution resolution, out bool bEnabled);
            VolumetricLightsSettings settings = new VolumetricLightsSettings();
            settings.Albedo = albedo;
            settings.WindDirection = windDir;
            settings.Anisotropy = anisotropy;
            settings.Density = density;
            settings.Samples = samples;
            settings.MaxScatteringDistance = maxScatteringDistance;
            settings.FogSpeed = fogSpeed;
            settings.FogScale = fogScale;
            settings.bFogEnabled = bFogEnabled;
            settings.EvalResolution = resolution;
            settings.bEnabled = bEnabled;
            return settings;
        }

        public static void SetShadowMapsSettings(ShadowMapsSettings value)
        {
            SetShadowMapsSettings_Native(value.PointLightShadowMapSize, value.SpotLightShadowMapSize, value.DirLightShadowMapSizes, value.bUse16BitDepth);
        }

        public static ShadowMapsSettings GetShadowMapsSettings()
        {
            ShadowMapsSettings result = new ShadowMapsSettings();
            result.DirLightShadowMapSizes = GetShadowMapsSettings_Native(out uint pointLightSize, out uint spotLightSize, out bool bUse16BitDepth);
            result.PointLightShadowMapSize = pointLightSize;
            result.SpotLightShadowMapSize = spotLightSize;
            result.bUse16BitDepth = bUse16BitDepth;
            return result;
        }

        public static void SetScreenSpaceShadowsSettings(ScreenSpaceShadowsSettings value)
        {
            SetScreenSpaceShadowsSettings_Native(value.Samples, value.HardShadowSamples, value.FadeOutSamples, value.SurfaceThickness, value.BilinearThreshold,
                value.ShadowContrast, value.bIgnoreEdgePixels, value.bUsePrecisionOffset, value.bBilinearSamplingOffsetMode, value.bUseEarlyOut);
        }

        public static ScreenSpaceShadowsSettings GetScreenSpaceShadowsSettings()
        {
            ScreenSpaceShadowsSettings value = new ScreenSpaceShadowsSettings();
            GetScreenSpaceShadowsSettings_Native(out value.Samples, out value.HardShadowSamples, out value.FadeOutSamples, out value.SurfaceThickness, out value.BilinearThreshold,
                out value.ShadowContrast, out value.bIgnoreEdgePixels, out value.bUsePrecisionOffset, out value.bBilinearSamplingOffsetMode, out value.bUseEarlyOut);
            return value;
        }

        public static void SetDepthOfFieldSettings(DepthOfFieldSettings value)
        {
            SetDepthOfFieldSettings_Native(ref value.ApertureShape, value.ApertureSize, value.FocalLength, value.COCScale, value.MaxCOC);
        }

        public static DepthOfFieldSettings GetDepthOfFieldSettings()
        {
            DepthOfFieldSettings result = new DepthOfFieldSettings();
            GetDepthOfFieldSettings_Native(out result.ApertureShape, out result.ApertureSize, out result.FocalLength, out result.COCScale, out result.MaxCOC);
            return result;
        }

        public static void SetMotionBlurSettings(MotionBlurSettings value)
        {
            SetMotionBlurSettings_Native(value.bEnabled, value.NumSamples, value.Strength, value.NoMotionBlurThreshold, value.LowMotionThreshold, value.bUseCheapOnLowMotion);
        }

        public static MotionBlurSettings GetMotionBlurSettings()
        {
            MotionBlurSettings result = new MotionBlurSettings();
            GetMotionBlurSettings_Native(out result.bEnabled, out result.NumSamples, out result.Strength, out result.NoMotionBlurThreshold, out result.LowMotionThreshold, out result.bUseCheapOnLowMotion);
            return result;
        }

        public static void SetAutoExposureSettings(AutoExposureSettings value)
        {
            SetAutoExposureSettings_Native(value.MinLogLum, value.MaxLogLum, value.AdaptationSpeed, value.AdaptationKey, value.bEnabled, value.bHalfResolution);
        }

        public static AutoExposureSettings GetAutoExposureSettings()
        {
            AutoExposureSettings result = new AutoExposureSettings();
            GetAutoExposureSettings_Native(out result.MinLogLum, out result.MaxLogLum, out result.AdaptationSpeed, out result.AdaptationKey, out result.bEnabled, out result.bHalfResolution);
            return result;
        }

        public static void SetScreenSpaceReflectionsSettings(ScreenSpaceReflectionsSettings value)
        {
            SetScreenSpaceReflectionsSettings_Native(value.VarianceThreshold, value.DepthBufferThickness, value.TemporalStabilityFactor, value.RoughnessThreshold,
                value.SamplesPerQuad, value.MaxTraversalIterations, value.MinTraversalOccupancy, value.bTemporalVarianceGuidedTracing, value.bInfiniteMissRayLength, value.bAdaptiveDepthThickness, value.bEnabled);
        }

        public static ScreenSpaceReflectionsSettings GetScreenSpaceReflectionsSettings()
        {
            ScreenSpaceReflectionsSettings result = new ScreenSpaceReflectionsSettings();
            GetScreenSpaceReflectionsSettings_Native(out result.VarianceThreshold, out result.DepthBufferThickness, out result.TemporalStabilityFactor, out result.RoughnessThreshold,
                out result.SamplesPerQuad, out result.MaxTraversalIterations, out result.MinTraversalOccupancy, out result.bTemporalVarianceGuidedTracing, out result.bInfiniteMissRayLength, out result.bAdaptiveDepthThickness, out result.bEnabled);

            return result;
        }

        public static void SetLensSettings(LensSettings value)
        {
            SetLensSettings_Native(value.bEnableChromaticAberration, value.bEnableVignette, value.bEnableFilmGrain, value.ChromaticIntensity, value.VignetteIntensity, value.FilmGrainScale, value.FilmGrainAmount, value.FilmGrainSeedUpdateRate);
        }

        public static LensSettings GetLensSettings()
        {
            LensSettings value = new LensSettings();
            GetLensSettings_Native(out value.bEnableChromaticAberration, out value.bEnableVignette, out value.bEnableFilmGrain, out value.ChromaticIntensity, out value.VignetteIntensity, out value.FilmGrainScale, out value.FilmGrainAmount, out value.FilmGrainSeedUpdateRate);
            return value;
        }

        // Returns active camera transform
        public static Transform GetCameraTransform()
        {
            GetCameraTransform_Native(out Transform result);
            return result;
        }

        public static Vector2 GetViewportSize()
        {
            GetViewportSize_Native(out Vector2 result);
            return result;
        }

        // Overrides the project's UI scale settings (Project Settings -> UI Scale) until `ResetUIScaleSettings()` is called.
        // Note: the override is kept when another scene is opened
        public static void SetUIScaleSettings(UIScaleSettings value)
        {
            SetUIScaleSettings_Native(ref value.ReferenceResolution, value.Mode, value.MatchWidthOrHeight);
        }

        // The settings in use. Either the project's, or the ones set by `SetUIScaleSettings()`
        public static UIScaleSettings GetUIScaleSettings()
        {
            UIScaleSettings value = new UIScaleSettings();
            GetUIScaleSettings_Native(out value.ReferenceResolution, out value.Mode, out value.MatchWidthOrHeight);
            return value;
        }

        // Reset back to the project's UI scale settings
        public static void ResetUIScaleSettings()
        {
            ResetUIScaleSettings_Native();
        }

        // Size of a reference pixel in viewport pixels. For example, `ReferencePixels * UIScale` gives viewport pixels
        public static float UIScale
        {
            get { return GetUIScale_Native(); }
        }

        public static bool bUseSkyAsBackground
        {
            set { SetUseSkyAsBackground_Native(value); }
            get { return GetUseSkyAsBackground_Native(); }
        }

        public static bool bRenderSkyboxEnabled
        {
            set { SetRenderSkyboxEnabled_Native(value); }
            get { return IsRenderSkyboxEnabled_Native(); }
        }

        public static bool bSkyboxEnabled
        {
            set { SetSkyboxEnabled_Native(value); }
            get { return IsSkyboxEnabled_Native(); }
        }

        public static float Gamma
        {
            set { SetGamma_Native(value); }
            get { return GetGamma_Native(); }
        }

        public static float Exposure
        {
            set { SetExposure_Native(value); }
            get { return GetExposure_Native(); }
        }
        
        public static float LineWidth
        {
            set { SetLineWidth_Native(value); }
            get { return GetLineWidth_Native(); }
        }

        public static TonemappingMethod Tonemapping
        {
            set { SetTonemappingMethod_Native(value); }
            get { return GetTonemappingMethod_Native(); }
        }

        public static AmbientOcclusion AO
        {
            set { SetAO_Native(value); }
            get { return GetAO_Native(); }
        }

        public static AAMethod AA
        {
            set { SetAAMethod_Native(value); }
            get { return GetAAMethod_Native(); }
        }

        public static bool GeometricSpecularAA
        {
            set { SetGeometricSpecularAAEnabled_Native(value); }
            get { return IsGeometricSpecularAAEnabled_Native(); }
        }

        // Scales the distances at which meshes switch to less detailed LODs: 2 - twice as far (higher quality), 0.5 - twice as close (faster).
        // 0 - the less detailed LODs are always used
        public static float LODDistanceScale
        {
            set { SetLODDistanceScale_Native(value); }
            get { return GetLODDistanceScale_Native(); }
        }

        public static bool OcclusionCulling
        {
            set { SetOcclusionCullingEnabled_Native(value); }
            get { return IsOcclusionCullingEnabled_Native(); }
        }

        // Hides the banding of smooth gradients in the 8-bit output by adding a bit of blue noise
        public static bool Dithering
        {
            set { SetDitheringEnabled_Native(value); }
            get { return IsDitheringEnabled_Native(); }
        }

        public static bool bVSync
        {
            set { SetVSyncEnabled_Native(value); }
            get { return GetVSyncEnabled_Native(); }
        }

        // Percentage-Closer Soft Shadows. Penumbras widen with the distance to the caster & the size of the light
        public static bool bEnablePCSS
        {
            set { SetPCSSEnabled_Native(value); }
            get { return GetPCSSEnabled_Native(); }
        }

        public static bool bTranslucentShadows
        {
            set { SetTranslucentShadowsEnabled_Native(value); }
            get { return GetTranslucentShadowsEnabled_Native(); }
        }

        public static bool bEnableCSMSmoothTransition
        {
            set { SetCSMSmoothTransitionEnabled_Native(value); }
            get { return GetCSMSmoothTransitionEnabled_Native(); }
        }

        public static bool bVisualizeCascades
        {
            set { SetVisualizeCascades_Native(value); }
            get { return GetVisualizeCascades_Native(); }
        }

        public static bool bVisualizeLightTiles
        {
            set { SetVisualizeLightTiles_Native(value); }
            get { return GetVisualizeLightTiles_Native(); }
        }

        public static bool bEnableObjectPicking
        {
            set { SetObjectPickingEnabled_Native(value); }
            get { return IsObjectPickingEnabled_Native(); }
        }

        public static bool bEnable2DObjectPicking
        {
            set { Set2DObjectPickingEnabled_Native(value); }
            get { return Is2DObjectPickingEnabled_Native(); }
        }

        public static bool bSortOpaqueParticles
        {
            set { SetSortOpaqueParticlesEnabled_Native(value); }
            get { return IsSortOpaqueParticlesEnabled_Native(); }
        }

        // Max number of particles that can be alive at once, across all emitters. Particle buffers grow on demand up to this limit.
        // Lowering it below the currently allocated amount kills all alive particles
        public static uint MaxParticlesBudget
        {
            set { SetMaxParticlesBudget_Native(value); }
            get { return GetMaxParticlesBudget_Native(); }
        }

        public static bool bEnableDebugLinesDepthTest
        {
            set { SetDebugLinesDepthTestEnabled_Native(value); }
            get { return IsDebugLinesDepthTestEnabled_Native(); }
        }

        public static uint TransparencyLayers
        {
            set { SetTransparencyLayers_Native(value); }
            get { return GetTransparencyLayers_Native(); }
        }

        // Native calls
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern UInt64 GetFrameNumber_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetGPUInfo_Native(out string vendor, out string device, out string driverVersion, out string apiVersion, out ulong deviceVRAM, out float maxAnisotropy,
            out bool bTextureCompressionASTC_LDR, out bool bTextureCompressionETC2, out bool bTextureCompressionBC);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetVRAMUsage_Native(out ulong used, out ulong budget, out ulong total, out bool bEstimated);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void DrawLine_Native(ref Color3 startColor, ref Color3 endColor, ref Vector3 start, ref Vector3 end);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void DrawTriangle_Native(ref Vector3 LocationV0, ref Color3 ColorV0, ref Vector3 LocationV1, ref Color3 ColorV1, ref Vector3 LocationV2, ref Color3 ColorV2);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void DrawArrow_Native(ref Vector3 start, ref Vector3 end, ref Vector3 up);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void DrawAABB_Native(ref AABB aabb, ref Transform worldTransform);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void DrawBox_Native(ref AABB aabb, ref Transform worldTransform);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void DrawCone_Native(ref Vector3 location, ref Quat rotation, float distance, float angleRad);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetFogSettings_Native(ref Color3 color, float minDistance, float maxDistance, float density, FogEquation equation, bool bEnabled);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetFogSettings_Native(out Color3 color, out float minDistance, out float maxDistance, out float density, out FogEquation equation, out bool bEnabled);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetBloomSettings_Native(GUID dirt, float threashold, float intensity, float dirtIntensity, float knee, bool bEnabled);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetBloomSettings_Native(out GUID dirtTexture, out float threashold, out float intensity, out float dirtIntensity, out float knee, out bool bEnabled);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetSSAOSettings_Native(uint samples, float radius, float bias);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetSSAOSettings_Native(out uint samples, out float radius, out float bias);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetGTAOSettings_Native(uint samples, uint stepsPerSample, float radius, float falloffRange, bool bGenerateBentNormals, bool bHalfRes);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetGTAOSettings_Native(out uint samples, out uint stepsPerSample, out float radius, out float falloffRange, out bool bGenerateBentNormals, out bool bHalfRes);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetPhotoLinearTonemappingSettings_Native(float sensetivity, float exposureTime, float fStop);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetPhotoLinearTonemappingSettings_Native(out float sensetivity, out float exposureTime, out float fStop);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetMSAASettings_Native(MSAASamples samples, float edgeThreshold);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetMSAASettings_Native(out MSAASamples samples, out float edgeThreshold);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetDepthPrepassSettings_Native(bool bEnable, bool bIncludeMasked);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetDepthPrepassSettings_Native(out bool bEnable, out bool bIncludeMasked);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetFilmicTonemappingSettings_Native(float whitePoint);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetFilmicTonemappingSettings_Native(out float whitePoint);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetAgXTonemappingSettings_Native(ref Vector3 slope, ref Vector3 power, ref Vector3 offset, float saturation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetAgXTonemappingSettings_Native(out Vector3 slope, out Vector3 power, out Vector3 offset, out float saturation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern float GetGamma_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetGamma_Native(float value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern float GetExposure_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetExposure_Native(float value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern float GetLineWidth_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetLineWidth_Native(float value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern TonemappingMethod GetTonemappingMethod_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetTonemappingMethod_Native(TonemappingMethod value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern AAMethod GetAAMethod_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetAAMethod_Native(AAMethod value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsGeometricSpecularAAEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetGeometricSpecularAAEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern float GetLODDistanceScale_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetLODDistanceScale_Native(float value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsOcclusionCullingEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetOcclusionCullingEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsDitheringEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetDitheringEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern AmbientOcclusion GetAO_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetAO_Native(AmbientOcclusion value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetVSyncEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool GetVSyncEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetPCSSEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool GetPCSSEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetTranslucentShadowsEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool GetTranslucentShadowsEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetUseSkyAsBackground_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool GetUseSkyAsBackground_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetSkyboxEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsSkyboxEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetRenderSkyboxEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsRenderSkyboxEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetCSMSmoothTransitionEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool GetCSMSmoothTransitionEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetVisualizeCascades_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool GetVisualizeCascades_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetVisualizeLightTiles_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool GetVisualizeLightTiles_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetObjectPickingEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsObjectPickingEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void Set2DObjectPickingEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool Is2DObjectPickingEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetSortOpaqueParticlesEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsSortOpaqueParticlesEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetMaxParticlesBudget_Native(uint value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern uint GetMaxParticlesBudget_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetDebugLinesDepthTestEnabled_Native(bool value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsDebugLinesDepthTestEnabled_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetTransparencyLayers_Native(uint value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern uint GetTransparencyLayers_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetSkySettings_Native(out Vector3 sunPos, out Color3 cloudsColor, out float skyIntensity, out float cloudsIntensity, out float scattering, out float cirrus, out float cumulus, out uint cumulusLayers, out bool bCirrus, out bool bCumulus);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetSkySettings_Native(ref Vector3 SunPos, ref Color3 CloudsColor, float skyIntensity, float cloudsIntensity, float scattering, float cirrus, float cumulus, uint cumulusLayers, bool bEnableCirrusClouds, bool bEnableCumulusClouds);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetVolumetricLightsSettings_Native(ref Vector3 albedo, float anisotropy, float density, uint samples, float maxScatteringDist, float fogSpeed, float fogScale, ref Vector3 windDir,
            bool bFogEnable, VolumetricLightsSettings.Resolution resolution, bool bEnable);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetVolumetricLightsSettings_Native(out Vector3 albedo, out float anisotropy, out float density, out uint samples, out float maxScatteringDist, out float fogSpeed, out float fogScale, out Vector3 windDir, out bool bFogEnable,
            out VolumetricLightsSettings.Resolution resolution, out bool bEnable);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern uint[] GetShadowMapsSettings_Native(out uint pointLightSize, out uint spotLightSize, out bool bUse16BitDepth);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetScreenSpaceShadowsSettings_Native(out uint samples, out uint hardShadowSamples, out uint fadeOutSamples, out float surfaceThickness, out float bilinearThreshold,
                out float shadowContrast, out bool bIgnoreEdgePixels, out bool bUsePrecisionOffset, out bool bBilinearSamplingOffsetMode, out bool bUseEarlyOut);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetDepthOfFieldSettings_Native(out Vector2 apertureShape, out float apertureSize, out float focalLength, out float COCScale, out float maxCOC);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetMotionBlurSettings_Native(out bool bEnabled, out uint numSamples, out float strength, out float noMotionBlurThreshold, out float lowMotionThreshold, out bool bUseCheapOnLowMotion);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetAutoExposureSettings_Native(out float minLogLum, out float maxLogLum, out float adaptationSpeed, out float adaptationKey, out bool bEnabled, out bool bHalfResolution);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetScreenSpaceReflectionsSettings_Native(out float varianceThreshold, out float depthBufferThickness, out float temporalStabilityFactor, out float roughnessThreshold,
                out uint samplesPerQuad, out uint maxTraversalIterations, out uint minTraversalOccupancy, out bool bTemporalVarianceGuidedTracing, out bool bInfiniteMissRayLength, out bool bAdaptiveDepthThickness, out bool bEnabled);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetLensSettings_Native(out bool bChromaticAberration, out bool bVignette, out bool bFilmGrain, out float chromaticIntensity, out float vignetteIntensity, out float filmGrainScale, out float filmGrainAmount, out float filmGrainSeedUpdateRate);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetShadowMapsSettings_Native(uint pointLightSize, uint spotLightSize, uint[] dirLightSizes, bool bUse16BitDepth);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetScreenSpaceShadowsSettings_Native(uint samples, uint hardShadowSamples, uint fadeOutSamples, float surfaceThickness, float bilinearThreshold,
                float shadowContrast, bool bIgnoreEdgePixels, bool bUsePrecisionOffset, bool bBilinearSamplingOffsetMode, bool bUseEarlyOut);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetDepthOfFieldSettings_Native(ref Vector2 apertureShape, float apertureSize, float focalLength, float COCScale, float maxCOC);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetMotionBlurSettings_Native(bool bEnabled, uint numSamples, float strength, float noMotionBlurThreshold, float lowMotionThreshold, bool bUseCheapOnLowMotion);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetAutoExposureSettings_Native(float minLogLum, float maxLogLum, float adaptationSpeed, float adaptationKey, bool bEnabled, bool bHalfResolution);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetScreenSpaceReflectionsSettings_Native(float varianceThreshold, float depthBufferThickness, float temporalStabilityFactor, float roughnessThreshold,
                uint samplesPerQuad, uint maxTraversalIterations, uint minTraversalOccupancy, bool bTemporalVarianceGuidedTracing, bool bInfiniteMissRayLength, bool bAdaptiveDepthThickness, bool bEnabled);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetLensSettings_Native(bool bChromaticAberration, bool bVignette, bool bFilmGrain, float chromaticIntensity, float vignetteIntensity, float filmGrainScale, float filmGrainAmount, float filmGrainSeedUpdateRate);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetCameraTransform_Native(out Transform transform);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetViewportSize_Native(out Vector2 size);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetUIScaleSettings_Native(ref Vector2 referenceResolution, UIScaleMode mode, float matchWidthOrHeight);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void GetUIScaleSettings_Native(out Vector2 referenceResolution, out UIScaleMode mode, out float matchWidthOrHeight);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void ResetUIScaleSettings_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern float GetUIScale_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetSkybox_Native(GUID cubemapID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern GUID GetSkybox_Native();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SetCubemapIntensity_Native(float intensity);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern float GetCubemapIntensity_Native();
    }
}
