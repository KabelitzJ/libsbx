using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  /** Declaration order matches scenes::environment_background. */
  public enum EnvironmentBackground : uint
  {
    Sky = 0,
    Color = 1,
  }

  /** Declaration order matches scenes::environment_ambient_source. */
  public enum AmbientSource : uint
  {
    Sky = 0,
    Color = 1,
    Disabled = 2,
  }

  /** Declaration order matches scenes::environment_reflection_source. */
  public enum ReflectionSource : uint
  {
    Sky = 0,
    Disabled = 1,
  }

  /** Declaration order matches scenes::sky_mode. */
  public enum SkyMode : uint
  {
    Panorama = 0,
    Physical = 1,
  }

  /**
   * A physically based atmosphere lit by the scene's sun (the shadow-casting directional light, else the first one); used with SkyMode Physical.
   * Scattering and absorption coefficients are per megameter; heights and radii are in km. The defaults are Earth's.
   * Mirrors interop.hpp's atmosphere_component_data.
   */
  [StructLayout(LayoutKind.Sequential)]
  public struct AtmosphereSettings
  {
    private ulong _nightSky;
    /** Below the horizon, and the light the ground bounces back up. */
    public Color GroundColor;
    /** How strongly haze scatters forward, around the sun: 0 to 0.99. */
    public float MieEccentricity;
    /** Times the light's angular diameter. */
    public float SunDiskScale;
    public float EnergyMultiplier;
    private uint _useDebanding;
    private uint _tintSun;
    public float PlanetRadius;
    public float AtmosphereHeight;
    public Vector3 RayleighScattering;
    public float RayleighScaleHeight;
    public float MieScattering;
    public float MieAbsorption;
    public float MieScaleHeight;
    public Vector3 OzoneAbsorption;

    /** An equirectangular panorama behind the atmosphere, seen where the sky is dark. */
    public Texture? NightSky
    {
      get => _nightSky != 0 ? new Texture2D(_nightSky) : null;
      set => _nightSky = value?.UUID ?? 0;
    }

    public bool UseDebanding
    {
      get => _useDebanding != 0;
      set => _useDebanding = value ? 1u : 0u;
    }

    /** The sun's light reaching the scene takes the atmosphere's color, red at sunset. */
    public bool TintSun
    {
      get => _tintSun != 0;
      set => _tintSun = value ? 1u : 0u;
    }
  } // struct AtmosphereSettings

  /**
   * Fog that fills the view and is lit by the scene's lights and their shadows, giving light shafts. FogVolume nodes add to it.
   * Mirrors interop.hpp's volumetric_fog_component_data.
   */
  [StructLayout(LayoutKind.Sequential)]
  public struct VolumetricFogSettings
  {
    private uint _enabled;
    /** Extinction per world unit. */
    public float Density;
    /** The share of light the fog scatters rather than absorbs. */
    public Color Albedo;
    /** Light the fog gives off itself. */
    public Color Emission;
    public float EmissionEnergy;
    /** -0.9 to 0.9; above 0 scatters forward, toward a camera looking at the light. */
    public float Anisotropy;
    /** World units in front of the camera the fog covers. */
    public float Length;
    /** Above 1 puts more slices near the camera. */
    public float DetailSpread;
    /** How much ambient light the fog scatters. */
    public float AmbientInject;
    /** 0 to 1: how much the fog covers the sky. */
    public float SkyAffect;
    private uint _temporalReprojectionEnabled;
    /** 0.5 to 0.99: more is smoother but slower to react. */
    public float TemporalReprojectionAmount;

    public bool Enabled
    {
      get => _enabled != 0;
      set => _enabled = value ? 1u : 0u;
    }

    /** Averages each froxel over several frames. */
    public bool TemporalReprojectionEnabled
    {
      get => _temporalReprojectionEnabled != 0;
      set => _temporalReprojectionEnabled = value ? 1u : 0u;
    }
  } // struct VolumetricFogSettings

  // Mirrors interop.hpp's world_environment_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct WorldEnvironmentData
  {
    public uint Background;
    public Color BackgroundColor;
    public float SkyIntensity;
    public uint AmbientSource;
    public Color AmbientColor;
    public float AmbientIntensity;
    public uint ReflectionSource;
    public uint FogEnabled;
    public Color FogColor;
    public float FogDensity;
    public float FogStart;
    public float FogHeightFalloff;
    public float FogBaseHeight;
    public float FogMaxOpacity;
    public uint FogAffectsSky;
    public uint SkyMode;
  } // struct WorldEnvironmentData

  /**
   * How the world around the scene looks and lights it: background, sky, ambient light, reflections, fog and volumetric fog.
   * A scene uses its first active one; Camera.Environment picks another for one camera.
   * The sky's environment map is set in the editor.
   */
  public class WorldEnvironment : Component
  {

    public EnvironmentBackground Background
    {
      get => (EnvironmentBackground)Get().Background;
      set { var data = Get(); data.Background = (uint)value; Set(data); }
    }

    /** Shown with Background Color, or with Sky when there is no environment map. */
    public Color BackgroundColor
    {
      get => Get().BackgroundColor;
      set { var data = Get(); data.BackgroundColor = value; Set(data); }
    }

    /** What draws the sky. */
    public SkyMode SkyMode
    {
      get => (SkyMode)Get().SkyMode;
      set { var data = Get(); data.SkyMode = (uint)value; Set(data); }
    }

    /** The physical sky; edit a copy and assign it back. */
    public AtmosphereSettings Atmosphere
    {
      get
      {
        var settings = new AtmosphereSettings();
        unsafe { InternalCalls.WorldEnvironment_GetAtmosphere(UUID, &settings); }
        return settings;
      }
      set { unsafe { InternalCalls.WorldEnvironment_SetAtmosphere(UUID, &value); } }
    }

    /** The volumetric fog; edit a copy and assign it back. */
    public VolumetricFogSettings VolumetricFog
    {
      get
      {
        var settings = new VolumetricFogSettings();
        unsafe { InternalCalls.WorldEnvironment_GetVolumetricFog(UUID, &settings); }
        return settings;
      }
      set { unsafe { InternalCalls.WorldEnvironment_SetVolumetricFog(UUID, &value); } }
    }

    /** The visible sky's brightness only. */
    public float SkyIntensity
    {
      get => Get().SkyIntensity;
      set { var data = Get(); data.SkyIntensity = value; Set(data); }
    }

    public AmbientSource AmbientSource
    {
      get => (AmbientSource)Get().AmbientSource;
      set { var data = Get(); data.AmbientSource = (uint)value; Set(data); }
    }

    /** The ambient light with AmbientSource Color, or with Sky when there is no environment map. */
    public Color AmbientColor
    {
      get => Get().AmbientColor;
      set { var data = Get(); data.AmbientColor = value; Set(data); }
    }

    /** Scales ambient light and sky reflections. */
    public float AmbientIntensity
    {
      get => Get().AmbientIntensity;
      set { var data = Get(); data.AmbientIntensity = value; Set(data); }
    }

    public ReflectionSource ReflectionSource
    {
      get => (ReflectionSource)Get().ReflectionSource;
      set { var data = Get(); data.ReflectionSource = (uint)value; Set(data); }
    }

    public bool FogEnabled
    {
      get => Get().FogEnabled != 0;
      set { var data = Get(); data.FogEnabled = value ? 1u : 0u; Set(data); }
    }

    /** Linear. */
    public Color FogColor
    {
      get => Get().FogColor;
      set { var data = Get(); data.FogColor = value; Set(data); }
    }

    /** Per world unit, at FogBaseHeight. */
    public float FogDensity
    {
      get => Get().FogDensity;
      set { var data = Get(); data.FogDensity = value; Set(data); }
    }

    /** World units from the camera before the fog begins. */
    public float FogStart
    {
      get => Get().FogStart;
      set { var data = Get(); data.FogStart = value; Set(data); }
    }

    /** Thins by e per 1 / FogHeightFalloff units above FogBaseHeight; 0 is the same at every height. */
    public float FogHeightFalloff
    {
      get => Get().FogHeightFalloff;
      set { var data = Get(); data.FogHeightFalloff = value; Set(data); }
    }

    public float FogBaseHeight
    {
      get => Get().FogBaseHeight;
      set { var data = Get(); data.FogBaseHeight = value; Set(data); }
    }

    public float FogMaxOpacity
    {
      get => Get().FogMaxOpacity;
      set { var data = Get(); data.FogMaxOpacity = value; Set(data); }
    }

    public bool FogAffectsSky
    {
      get => Get().FogAffectsSky != 0;
      set { var data = Get(); data.FogAffectsSky = value ? 1u : 0u; Set(data); }
    }

    private WorldEnvironmentData Get()
    {
      var data = new WorldEnvironmentData();
      unsafe { InternalCalls.WorldEnvironment_Get(UUID, &data); }
      return data;
    }

    private void Set(WorldEnvironmentData data)
    {
      unsafe { InternalCalls.WorldEnvironment_Set(UUID, &data); }
    }

  } // class WorldEnvironment

} // namespace Sbx.Core.Components
