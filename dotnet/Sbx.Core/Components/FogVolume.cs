using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  /** Declaration order matches scenes::fog_volume_shape. */
  public enum FogVolumeShape : uint
  {
    Ellipsoid = 0,
    /** Tip at +Y, base at -Y. */
    Cone = 1,
    /** Along Y. */
    Cylinder = 2,
    Box = 3,
    /** The whole volumetric fog range; Size and EdgeFade are ignored. */
    World = 4,
  }

  // Mirrors interop.hpp's fog_volume_component_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct FogVolumeData
  {
    public uint Shape;
    public Vector3 Size;
    public float Density;
    public Color Albedo;
    public Color Emission;
    public float HeightFalloff;
    public float EdgeFade;
  } // struct FogVolumeData

  /**
   * Adds fog inside a shape, or removes it with a negative density.
   * Needs the world environment's volumetric fog, whose density may be 0 to have fog only inside volumes.
   * The shape fits inside Size, centered on the node and scaled and turned with it.
   */
  public class FogVolume : Component
  {

    public FogVolumeShape Shape
    {
      get => (FogVolumeShape)Get().Shape;
      set { var data = Get(); data.Shape = (uint)value; Set(data); }
    }

    public Vector3 Size
    {
      get => Get().Size;
      set { var data = Get(); data.Size = value; Set(data); }
    }

    /** Added to the fog's extinction per world unit; negative removes fog. */
    public float Density
    {
      get => Get().Density;
      set { var data = Get(); data.Density = value; Set(data); }
    }

    public Color Albedo
    {
      get => Get().Albedo;
      set { var data = Get(); data.Albedo = value; Set(data); }
    }

    /** Light given off per unit of density. */
    public Color Emission
    {
      get => Get().Emission;
      set { var data = Get(); data.Emission = value; Set(data); }
    }

    /** Thins by e per 1 / HeightFalloff world units above the node; 0 is the same at every height. */
    public float HeightFalloff
    {
      get => Get().HeightFalloff;
      set { var data = Get(); data.HeightFalloff = value; Set(data); }
    }

    /** 0 to 1: the fraction of the shape, from its surface inward, over which the density fades in. */
    public float EdgeFade
    {
      get => Get().EdgeFade;
      set { var data = Get(); data.EdgeFade = value; Set(data); }
    }

    private FogVolumeData Get()
    {
      var data = new FogVolumeData();
      unsafe { InternalCalls.FogVolume_Get(UUID, &data); }
      return data;
    }

    private void Set(FogVolumeData data)
    {
      unsafe { InternalCalls.FogVolume_Set(UUID, &data); }
    }

  } // class FogVolume

} // namespace Sbx.Core.Components
