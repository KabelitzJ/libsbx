using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  // Mirrors interop.hpp's spot_light_component_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct SpotLightData
  {
    /// <summary>The light's color.</summary>
    public Color Color;
    /// <summary>Brightness, at least 0.</summary>
    public float Intensity;
    /// <summary>World units the light reaches.</summary>
    public float Range;
    /// <summary>Radians from the axis where the falloff starts.</summary>
    public float InnerAngle;
    /// <summary>Radians from the axis where the light ends, kept at least InnerAngle.</summary>
    public float OuterAngle;
    /// <summary>Whether the light casts shadows.</summary>
    public uint CastsShadows;
  } // struct SpotLightData

  /// <summary>
  /// A cone of light along the node's -Z, like a flashlight or a street lamp.
  /// Full strength inside InnerAngle, fading to nothing at OuterAngle.
  /// </summary>
  public class SpotLight : Component
  {

    /// <summary>The light's color.</summary>
    public Color Color
    {
      get => Get().Color;
      set { var data = Get(); data.Color = value; Set(data); }
    }

    /// <summary>Brightness, at least 0.</summary>
    public float Intensity
    {
      get => Get().Intensity;
      set { var data = Get(); data.Intensity = value; Set(data); }
    }

    /// <summary>World units the light reaches.</summary>
    public float Range
    {
      get => Get().Range;
      set { var data = Get(); data.Range = value; Set(data); }
    }

    /// <summary>Radians from the axis where the falloff starts.</summary>
    public float InnerAngle
    {
      get => Get().InnerAngle;
      set { var data = Get(); data.InnerAngle = value; Set(data); }
    }

    /// <summary>Radians from the axis where the light ends, kept at least InnerAngle.</summary>
    public float OuterAngle
    {
      get => Get().OuterAngle;
      set { var data = Get(); data.OuterAngle = value; Set(data); }
    }

    /// <summary>Whether the light casts shadows.</summary>
    public bool CastsShadows
    {
      get => Get().CastsShadows != 0;
      set { var data = Get(); data.CastsShadows = value ? 1u : 0u; Set(data); }
    }

    private SpotLightData Get()
    {
      var data = new SpotLightData();
      unsafe { InternalCalls.SpotLight_Get(UUID, &data); }
      return data;
    }

    private void Set(SpotLightData data)
    {
      unsafe { InternalCalls.SpotLight_Set(UUID, &data); }
    }

  } // class SpotLight

} // namespace Sbx.Core.Components
