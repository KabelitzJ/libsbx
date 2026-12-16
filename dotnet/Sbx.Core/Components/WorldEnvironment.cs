using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  /// <summary>What fills the view behind the scene.</summary>
  public enum EnvironmentBackground : uint
  {
    /// <summary>The sky.</summary>
    Sky = 0,
    /// <summary>A solid color.</summary>
    Color = 1,
  }

  /// <summary>Where ambient light comes from.</summary>
  public enum AmbientSource : uint
  {
    /// <summary>The sky.</summary>
    Sky = 0,
    /// <summary>A solid color.</summary>
    Color = 1,
    /// <summary>No ambient light.</summary>
    Disabled = 2,
  }

  /// <summary>Where reflections come from.</summary>
  public enum ReflectionSource : uint
  {
    /// <summary>The sky.</summary>
    Sky = 0,
    /// <summary>No sky reflections.</summary>
    Disabled = 1,
  }

  /// <summary>What draws the sky.</summary>
  public enum SkyMode : uint
  {
    /// <summary>The environment's panorama image.</summary>
    Panorama = 0,
    /// <summary>A physically based atmosphere.</summary>
    Physical = 1,
  }

  /// <summary>
  /// A physically based atmosphere lit by the scene's sun (the shadow-casting directional light, else the first one); used with SkyMode Physical.
  /// Scattering and absorption coefficients are per megameter; heights and radii are in km.
  /// The defaults are Earth's.
  ///
  /// </summary>
  [StructLayout(LayoutKind.Sequential)]
  public struct AtmosphereSettings
  {
    private ulong _nightSky;
    /// <summary>Below the horizon, and the light the ground bounces back up.</summary>
    public Color GroundColor;
    /// <summary>How strongly haze scatters forward, around the sun: 0 to 0.99.</summary>
    public float MieEccentricity;
    /// <summary>Times the light's angular diameter.</summary>
    public float SunDiskScale;
    /// <summary>Scales the sky's brightness.</summary>
    public float EnergyMultiplier;
    private uint _useDebanding;
    private uint _tintSun;
    /// <summary>In km.</summary>
    public float PlanetRadius;
    /// <summary>In km.</summary>
    public float AtmosphereHeight;
    /// <summary>Per megameter.</summary>
    public Vector3 RayleighScattering;
    /// <summary>In km.</summary>
    public float RayleighScaleHeight;
    /// <summary>Per megameter.</summary>
    public float MieScattering;
    /// <summary>Per megameter.</summary>
    public float MieAbsorption;
    /// <summary>In km.</summary>
    public float MieScaleHeight;
    /// <summary>Per megameter.</summary>
    public Vector3 OzoneAbsorption;

    /// <summary>An equirectangular panorama behind the atmosphere, seen where the sky is dark.</summary>
    public Texture? NightSky
    {
      get => _nightSky != 0 ? new Texture2D(_nightSky) : null;
      set => _nightSky = value?.UUID ?? 0;
    }

    /// <summary>Whether the sky is dithered against color banding.</summary>
    public bool UseDebanding
    {
      get => _useDebanding != 0;
      set => _useDebanding = value ? 1u : 0u;
    }

    /// <summary>The sun's light reaching the scene takes the atmosphere's color, red at sunset.</summary>
    public bool TintSun
    {
      get => _tintSun != 0;
      set => _tintSun = value ? 1u : 0u;
    }
  } // struct AtmosphereSettings

  /// <summary>
  /// Fog that fills the view and is lit by the scene's lights and their shadows, giving light shafts.
  /// FogVolume nodes add to it.
  ///
  /// </summary>
  [StructLayout(LayoutKind.Sequential)]
  public struct VolumetricFogSettings
  {
    private uint _enabled;
    /// <summary>Extinction per world unit.</summary>
    public float Density;
    /// <summary>The share of light the fog scatters rather than absorbs.</summary>
    public Color Albedo;
    /// <summary>Light the fog gives off itself.</summary>
    public Color Emission;
    /// <summary>Scales the emission.</summary>
    public float EmissionEnergy;
    /// <summary>-0.9 to 0.9; above 0 scatters forward, toward a camera looking at the light.</summary>
    public float Anisotropy;
    /// <summary>World units in front of the camera the fog covers.</summary>
    public float Length;
    /// <summary>Above 1 puts more slices near the camera.</summary>
    public float DetailSpread;
    /// <summary>How much ambient light the fog scatters.</summary>
    public float AmbientInject;
    /// <summary>0 to 1: how much the fog covers the sky.</summary>
    public float SkyAffect;
    private uint _temporalReprojectionEnabled;
    /// <summary>0.5 to 0.99: more is smoother but slower to react.</summary>
    public float TemporalReprojectionAmount;

    /// <summary>Whether volumetric fog is on.</summary>
    public bool Enabled
    {
      get => _enabled != 0;
      set => _enabled = value ? 1u : 0u;
    }

    /// <summary>Averages each froxel over several frames.</summary>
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
    /// <summary>What fills the view behind the scene.</summary>
    public uint Background;
    /// <summary>Shown with a color background, or with a sky that has no environment map.</summary>
    public Color BackgroundColor;
    /// <summary>The visible sky's brightness only.</summary>
    public float SkyIntensity;
    /// <summary>Where ambient light comes from.</summary>
    public uint AmbientSource;
    /// <summary>The ambient light with a color ambient source, or with a sky that has no environment map.</summary>
    public Color AmbientColor;
    /// <summary>Scales ambient light and sky reflections.</summary>
    public float AmbientIntensity;
    /// <summary>Where reflections come from.</summary>
    public uint ReflectionSource;
    /// <summary>Whether distance fog is on.</summary>
    public uint FogEnabled;
    /// <summary>Linear color of the fog.</summary>
    public Color FogColor;
    /// <summary>Per world unit, at FogBaseHeight.</summary>
    public float FogDensity;
    /// <summary>World units from the camera before the fog begins.</summary>
    public float FogStart;
    /// <summary>Thins by e per 1 / FogHeightFalloff units above FogBaseHeight, 0 is the same at every height.</summary>
    public float FogHeightFalloff;
    /// <summary>World height at which FogDensity applies.</summary>
    public float FogBaseHeight;
    /// <summary>Upper limit of the fog's opacity, 0 to 1.</summary>
    public float FogMaxOpacity;
    /// <summary>Whether the fog also covers the sky.</summary>
    public uint FogAffectsSky;
    /// <summary>What draws the sky.</summary>
    public uint SkyMode;
  } // struct WorldEnvironmentData

  /// <summary>
  /// How the world around the scene looks and lights it: background, sky, ambient light, reflections, fog and volumetric fog.
  /// A scene uses its first active one; Camera.Environment picks another for one camera.
  /// The sky's environment map is set in the editor.
  /// </summary>
  public class WorldEnvironment : Component
  {

    /// <summary>What fills the view behind the scene.</summary>
    public EnvironmentBackground Background
    {
      get => (EnvironmentBackground)Get().Background;
      set { var data = Get(); data.Background = (uint)value; Set(data); }
    }

    /// <summary>Shown with a color background, or with a sky that has no environment map.</summary>
    public Color BackgroundColor
    {
      get => Get().BackgroundColor;
      set { var data = Get(); data.BackgroundColor = value; Set(data); }
    }

    /// <summary>What draws the sky.</summary>
    public SkyMode SkyMode
    {
      get => (SkyMode)Get().SkyMode;
      set { var data = Get(); data.SkyMode = (uint)value; Set(data); }
    }

    /// <summary>The physical sky; edit a copy and assign it back.</summary>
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

    /// <summary>The volumetric fog; edit a copy and assign it back.</summary>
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

    /// <summary>The visible sky's brightness only.</summary>
    public float SkyIntensity
    {
      get => Get().SkyIntensity;
      set { var data = Get(); data.SkyIntensity = value; Set(data); }
    }

    /// <summary>Where ambient light comes from.</summary>
    public AmbientSource AmbientSource
    {
      get => (AmbientSource)Get().AmbientSource;
      set { var data = Get(); data.AmbientSource = (uint)value; Set(data); }
    }

    /// <summary>The ambient light with a color ambient source, or with a sky that has no environment map.</summary>
    public Color AmbientColor
    {
      get => Get().AmbientColor;
      set { var data = Get(); data.AmbientColor = value; Set(data); }
    }

    /// <summary>Scales ambient light and sky reflections.</summary>
    public float AmbientIntensity
    {
      get => Get().AmbientIntensity;
      set { var data = Get(); data.AmbientIntensity = value; Set(data); }
    }

    /// <summary>Where reflections come from.</summary>
    public ReflectionSource ReflectionSource
    {
      get => (ReflectionSource)Get().ReflectionSource;
      set { var data = Get(); data.ReflectionSource = (uint)value; Set(data); }
    }

    /// <summary>Whether distance fog is on.</summary>
    public bool FogEnabled
    {
      get => Get().FogEnabled != 0;
      set { var data = Get(); data.FogEnabled = value ? 1u : 0u; Set(data); }
    }

    /// <summary>Linear color of the fog.</summary>
    public Color FogColor
    {
      get => Get().FogColor;
      set { var data = Get(); data.FogColor = value; Set(data); }
    }

    /// <summary>Per world unit, at FogBaseHeight.</summary>
    public float FogDensity
    {
      get => Get().FogDensity;
      set { var data = Get(); data.FogDensity = value; Set(data); }
    }

    /// <summary>World units from the camera before the fog begins.</summary>
    public float FogStart
    {
      get => Get().FogStart;
      set { var data = Get(); data.FogStart = value; Set(data); }
    }

    /// <summary>Thins by e per 1 / FogHeightFalloff units above FogBaseHeight, 0 is the same at every height.</summary>
    public float FogHeightFalloff
    {
      get => Get().FogHeightFalloff;
      set { var data = Get(); data.FogHeightFalloff = value; Set(data); }
    }

    /// <summary>World height at which FogDensity applies.</summary>
    public float FogBaseHeight
    {
      get => Get().FogBaseHeight;
      set { var data = Get(); data.FogBaseHeight = value; Set(data); }
    }

    /// <summary>Upper limit of the fog's opacity, 0 to 1.</summary>
    public float FogMaxOpacity
    {
      get => Get().FogMaxOpacity;
      set { var data = Get(); data.FogMaxOpacity = value; Set(data); }
    }

    /// <summary>Whether the fog also covers the sky.</summary>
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
