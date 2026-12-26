using System.Runtime.InteropServices;
using Sbx.Core.Math;

namespace Sbx.Core
{
  /// <summary>Distance or screen band.</summary>
  public enum DepthOfFieldMode : uint
  {
    /// <summary>Sharp around FocusDistance from the camera.</summary>
    Distance = 0,
    /// <summary>Sharp in a horizontal band of the screen (tilt-shift), independent of depth.</summary>
    ScreenBand = 1,
  }

  /// <summary>Screen space anti-aliasing.</summary>
  public enum AntiAliasingMode : uint
  {
    /// <summary>No anti-aliasing.</summary>
    None = 0,
    /// <summary>
    /// Smooths every edge on screen, including shader and alpha-cutout ones, at the cost of some sharpness.
    /// Combines with RenderSettings.MsaaSamples.
    /// </summary>
    Fxaa = 1,
  }

  /// <summary>How the lit image is brought into the range a screen can show.</summary>
  public enum Tonemapper : uint
  {
    /// <summary>Contrasty, with deep blacks and saturated highlights.</summary>
    Aces = 0,
    /// <summary>Flatter: keeps detail in the dark and lets bright colors fade to white.</summary>
    Agx = 1,
  }

  /// <summary>
  /// A camera's post processing, everything between the lit image and the UI.
  /// It is a copy: read it, change fields and assign it back.
  /// Every effect is off or neutral by default.
  /// </summary>
  [StructLayout(LayoutKind.Sequential)]
  public struct PostProcessSettings
  {
    /// <summary>EV stops, applied as exp2(Exposure) before tonemapping; 0 = unchanged.</summary>
    public float Exposure;

    private uint _bloomEnabled;
    /// <summary>Strength of the glow around bright areas.</summary>
    public float BloomIntensity;
    /// <summary>Brightness above which pixels bloom.</summary>
    public float BloomThreshold;
    /// <summary>Softness of the threshold.</summary>
    public float BloomKnee;

    private uint _depthOfFieldEnabled;
    private uint _depthOfFieldMode;
    /// <summary>Distance mode: world units from the camera where it's sharpest.</summary>
    public float FocusDistance;
    /// <summary>Distance mode: depth of the sharp zone (world units); the blur ramps in over as much again.</summary>
    public float FocusRange;
    /// <summary>Screen band mode: the sharp band's centre, as a fraction of the screen height from the top.</summary>
    public float BandCenter;
    /// <summary>Screen band mode: the sharp band's height (fraction of the screen); the blur ramps in over as much again.</summary>
    public float BandHeight;
    /// <summary>Full blur radius, as a fraction of the screen height.</summary>
    public float MaxBlur;
    /// <summary>Taps per pixel (1..64): quality vs cost.</summary>
    public uint BlurSamples;

    private ulong _lut;
    /// <summary>0 ignores the lookup table, 1 applies it fully.</summary>
    public float LutContribution;
    /// <summary>Contrast adjustment.</summary>
    public float Contrast;
    /// <summary>Saturation adjustment.</summary>
    public float Saturation;

    private uint _ambientOcclusionEnabled;
    /// <summary>World units: how far away geometry still darkens a point.</summary>
    public float AmbientOcclusionRadius;
    /// <summary>Strength of the darkening.</summary>
    public float AmbientOcclusionIntensity;
    /// <summary>Hemisphere samples per (half-resolution) pixel, 1..32.</summary>
    public uint AmbientOcclusionSamples;

    private uint _antiAliasing;
    private uint _tonemapper;

    /// <summary>How the lit image is brought into the range a screen can show.</summary>
    public Tonemapper Tonemapper
    {
      get => (Tonemapper)_tonemapper;
      set => _tonemapper = (uint)value;
    }

    /// <summary>The anti-aliasing mode.</summary>
    public AntiAliasingMode AntiAliasing
    {
      get => (AntiAliasingMode)_antiAliasing;
      set => _antiAliasing = (uint)value;
    }

    /// <summary>Whether ambient occlusion is on.</summary>
    public bool AmbientOcclusionEnabled
    {
      get => _ambientOcclusionEnabled != 0;
      set => _ambientOcclusionEnabled = value ? 1u : 0u;
    }

    /// <summary>Whether bloom is on.</summary>
    public bool BloomEnabled
    {
      get => _bloomEnabled != 0;
      set => _bloomEnabled = value ? 1u : 0u;
    }

    /// <summary>Whether depth of field is on.</summary>
    public bool DepthOfFieldEnabled
    {
      get => _depthOfFieldEnabled != 0;
      set => _depthOfFieldEnabled = value ? 1u : 0u;
    }

    /// <summary>Distance or screen band.</summary>
    public DepthOfFieldMode DepthOfFieldMode
    {
      get => (DepthOfFieldMode)_depthOfFieldMode;
      set => _depthOfFieldMode = (uint)value;
    }

    /// <summary>
    /// Colour grading lookup table (a size*size x size strip), or null for none.
    /// Always used unorm, however it was loaded.
    /// </summary>
    public Texture? Lut
    {
      get => _lut != 0 ? Texture2D.FromHandle(_lut) as Texture2D : null;
      set => _lut = value?.UUID ?? 0;
    }
  } // struct PostProcessSettings
} // namespace Sbx.Core
