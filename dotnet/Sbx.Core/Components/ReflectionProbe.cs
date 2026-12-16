using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  // Mirrors interop.hpp's reflection_probe_component_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct ReflectionProbeData
  {
    /// <summary>Half extents along the node's axes.</summary>
    public Vector3 BoxExtents;
    /// <summary>How far inside the box the probe fades in from its faces.</summary>
    public float BlendDistance;
    /// <summary>Brightness of the reflection.</summary>
    public float Intensity;
    /// <summary>Where boxes overlap, higher wins, equal importance prefers the smaller box.</summary>
    public int Importance;
    /// <summary>Corrects reflections for the box's walls, off treats the capture as infinitely far.</summary>
    public uint BoxProjection;
  } // struct ReflectionProbeData

  /// <summary>
  /// Surfaces inside its box reflect its baked capture instead of the sky.
  /// The box is centered on the node and turns with it, ignoring its scale.
  /// Baking happens in the editor; these are the settings a script can change at runtime.
  /// </summary>
  public class ReflectionProbe : Component
  {

    /// <summary>Half extents along the node's axes.</summary>
    public Vector3 BoxExtents
    {
      get => Get().BoxExtents;
      set { var data = Get(); data.BoxExtents = value; Set(data); }
    }

    /// <summary>How far inside the box the probe fades in from its faces.</summary>
    public float BlendDistance
    {
      get => Get().BlendDistance;
      set { var data = Get(); data.BlendDistance = value; Set(data); }
    }

    /// <summary>Brightness of the reflection.</summary>
    public float Intensity
    {
      get => Get().Intensity;
      set { var data = Get(); data.Intensity = value; Set(data); }
    }

    /// <summary>Where boxes overlap, higher wins, equal importance prefers the smaller box.</summary>
    public int Importance
    {
      get => Get().Importance;
      set { var data = Get(); data.Importance = value; Set(data); }
    }

    /// <summary>Corrects reflections for the box's walls, off treats the capture as infinitely far.</summary>
    public bool BoxProjection
    {
      get => Get().BoxProjection != 0;
      set { var data = Get(); data.BoxProjection = value ? 1u : 0u; Set(data); }
    }

    private ReflectionProbeData Get()
    {
      var data = new ReflectionProbeData();
      unsafe { InternalCalls.ReflectionProbe_Get(UUID, &data); }
      return data;
    }

    private void Set(ReflectionProbeData data)
    {
      unsafe { InternalCalls.ReflectionProbe_Set(UUID, &data); }
    }

  } // class ReflectionProbe

} // namespace Sbx.Core.Components
