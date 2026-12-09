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
  } // struct WorldEnvironmentData

  /**
   * How the world around the scene looks and lights it: background, sky, ambient light, reflections and fog.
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
