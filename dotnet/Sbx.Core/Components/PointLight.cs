using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  // Mirrors interop.hpp's point_light_component_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct PointLightData
  {
    /// <summary>The light's color.</summary>
    public Color Color;
    /// <summary>Brightness, at least 0.</summary>
    public float Intensity;
    /// <summary>World units the light reaches.</summary>
    public float Range;
    /// <summary>Whether the light casts shadows. Expensive: the surroundings are drawn once for each of six directions.</summary>
    public uint CastsShadows;
  } // struct PointLightData

  /// <summary>
  /// Light in every direction from the node, like a bulb or a fire.
  /// It weakens with the square of the distance and ends at Range.
  /// </summary>
  public class PointLight : Component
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

    /// <summary>Whether the light casts shadows. Expensive: the surroundings are drawn once for each of six directions.</summary>
    public bool CastsShadows
    {
      get => Get().CastsShadows != 0;
      set { var data = Get(); data.CastsShadows = value ? 1u : 0u; Set(data); }
    }

    private PointLightData Get()
    {
      var data = new PointLightData();
      unsafe { InternalCalls.PointLight_Get(UUID, &data); }
      return data;
    }

    private void Set(PointLightData data)
    {
      unsafe { InternalCalls.PointLight_Set(UUID, &data); }
    }

  } // class PointLight

} // namespace Sbx.Core.Components
