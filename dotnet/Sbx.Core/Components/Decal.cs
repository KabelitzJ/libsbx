using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  // Mirrors interop.hpp's decal_component_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct DecalData
  {
    /// <summary>
    /// sRGB albedo, its alpha masks the decal.
    /// Null projects Color alone.
    /// </summary>
    public ulong Albedo;
    /// <summary>Tangent-space normal map in the decal's X/Y plane.</summary>
    public ulong Normal;
    /// <summary>Multiplies the albedo.</summary>
    public Color Color;
    /// <summary>0 invisible to 1 fully opaque.</summary>
    public float Opacity;
    /// <summary>How strongly the normal map is applied.</summary>
    public float NormalStrength;
    /// <summary>Radians between the surface normal and the decal's +Z where the decal starts fading.</summary>
    public float AngleFadeStart;
    /// <summary>Radians where the decal is gone.</summary>
    public float AngleFadeEnd;
    /// <summary>Fraction of the box depth faded out at its near and far faces.</summary>
    public float EdgeFade;
    /// <summary>Higher draws over lower.</summary>
    public int SortOrder;
  } // struct DecalData

  /// <summary>
  /// Projects textures onto the opaque surfaces inside its box: the unit cube under the node's transform, projecting along the node's -Z.
  /// Scale the node to size the box.
  /// Transparent surfaces don't receive decals.
  /// </summary>
  public class Decal : Component
  {

    /// <summary>
    /// sRGB albedo, its alpha masks the decal.
    /// Null projects Color alone.
    /// </summary>
    public Texture? Albedo
    {
      get { var data = Get(); return data.Albedo != 0 ? new Texture2D(data.Albedo) : null; }
      set { var data = Get(); data.Albedo = value?.UUID ?? 0; Set(data); }
    }

    /// <summary>Tangent-space normal map in the decal's X/Y plane.</summary>
    public Texture? Normal
    {
      get { var data = Get(); return data.Normal != 0 ? new Texture2D(data.Normal) : null; }
      set { var data = Get(); data.Normal = value?.UUID ?? 0; Set(data); }
    }

    /// <summary>Multiplies the albedo.</summary>
    public Color Color
    {
      get => Get().Color;
      set { var data = Get(); data.Color = value; Set(data); }
    }

    /// <summary>0 invisible to 1 fully opaque.</summary>
    public float Opacity
    {
      get => Get().Opacity;
      set { var data = Get(); data.Opacity = value; Set(data); }
    }

    /// <summary>How strongly the normal map is applied.</summary>
    public float NormalStrength
    {
      get => Get().NormalStrength;
      set { var data = Get(); data.NormalStrength = value; Set(data); }
    }

    /// <summary>Radians between the surface normal and the decal's +Z where the decal starts fading.</summary>
    public float AngleFadeStart
    {
      get => Get().AngleFadeStart;
      set { var data = Get(); data.AngleFadeStart = value; Set(data); }
    }

    /// <summary>Radians where the decal is gone.</summary>
    public float AngleFadeEnd
    {
      get => Get().AngleFadeEnd;
      set { var data = Get(); data.AngleFadeEnd = value; Set(data); }
    }

    /// <summary>Fraction of the box depth faded out at its near and far faces.</summary>
    public float EdgeFade
    {
      get => Get().EdgeFade;
      set { var data = Get(); data.EdgeFade = value; Set(data); }
    }

    /// <summary>Higher draws over lower.</summary>
    public int SortOrder
    {
      get => Get().SortOrder;
      set { var data = Get(); data.SortOrder = value; Set(data); }
    }

    private DecalData Get()
    {
      var data = new DecalData();
      unsafe { InternalCalls.Decal_Get(UUID, &data); }
      return data;
    }

    private void Set(DecalData data)
    {
      unsafe { InternalCalls.Decal_Set(UUID, &data); }
    }

  } // class Decal

} // namespace Sbx.Core.Components
