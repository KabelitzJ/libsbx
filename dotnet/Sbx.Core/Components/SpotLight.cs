using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  // Mirrors interop.hpp's spot_light_component_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct SpotLightData
  {
    public Color Color;
    public float Intensity;
    public float Range;
    public float InnerAngle;
    public float OuterAngle;
    public uint CastsShadows;
  } // struct SpotLightData

  /**
   * A cone of light along the node's -Z, like a flashlight or a street lamp.
   * Full strength inside InnerAngle, fading to nothing at OuterAngle.
   */
  public class SpotLight : Component
  {

    public Color Color
    {
      get => Get().Color;
      set { var data = Get(); data.Color = value; Set(data); }
    }

    /** At least 0. */
    public float Intensity
    {
      get => Get().Intensity;
      set { var data = Get(); data.Intensity = value; Set(data); }
    }

    /** World units the light reaches. */
    public float Range
    {
      get => Get().Range;
      set { var data = Get(); data.Range = value; Set(data); }
    }

    /** Radians from the axis where the falloff starts. */
    public float InnerAngle
    {
      get => Get().InnerAngle;
      set { var data = Get(); data.InnerAngle = value; Set(data); }
    }

    /** Radians from the axis where the light ends; kept at least InnerAngle. */
    public float OuterAngle
    {
      get => Get().OuterAngle;
      set { var data = Get(); data.OuterAngle = value; Set(data); }
    }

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
