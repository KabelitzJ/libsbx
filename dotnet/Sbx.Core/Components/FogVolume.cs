using System.Runtime.InteropServices;

using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  /// <summary>The shape of a fog volume.</summary>
  public enum FogVolumeShape : uint
  {
    /// <summary>An ellipsoid filling Size.</summary>
    Ellipsoid = 0,
    /// <summary>Tip at +Y, base at -Y.</summary>
    Cone = 1,
    /// <summary>Along Y.</summary>
    Cylinder = 2,
    /// <summary>A box.</summary>
    Box = 3,
    /// <summary>The whole volumetric fog range; Size and EdgeFade are ignored.</summary>
    World = 4,
  }

  // Mirrors interop.hpp's fog_volume_component_data.
  [StructLayout(LayoutKind.Sequential)]
  internal struct FogVolumeData
  {
    /// <summary>The volume's shape.</summary>
    public uint Shape;
    /// <summary>Extent of the shape.</summary>
    public Vector3 Size;
    /// <summary>Added to the fog's extinction per world unit, negative removes fog.</summary>
    public float Density;
    /// <summary>Color of the light the fog scatters.</summary>
    public Color Albedo;
    /// <summary>Light given off per unit of density.</summary>
    public Color Emission;
    /// <summary>Thins by e per 1 / HeightFalloff world units above the node, 0 is the same at every height.</summary>
    public float HeightFalloff;
    /// <summary>0 to 1: the fraction of the shape, from its surface inward, over which the density fades in.</summary>
    public float EdgeFade;
  } // struct FogVolumeData

  /// <summary>
  /// Adds fog inside a shape, or removes it with a negative density.
  /// Needs the world environment's volumetric fog, whose density may be 0 to have fog only inside volumes.
  /// The shape fits inside Size, centered on the node and scaled and turned with it.
  /// </summary>
  public class FogVolume : Component
  {

    /// <summary>The volume's shape.</summary>
    public FogVolumeShape Shape
    {
      get => (FogVolumeShape)Get().Shape;
      set { var data = Get(); data.Shape = (uint)value; Set(data); }
    }

    /// <summary>Extent of the shape.</summary>
    public Vector3 Size
    {
      get => Get().Size;
      set { var data = Get(); data.Size = value; Set(data); }
    }

    /// <summary>Added to the fog's extinction per world unit, negative removes fog.</summary>
    public float Density
    {
      get => Get().Density;
      set { var data = Get(); data.Density = value; Set(data); }
    }

    /// <summary>Color of the light the fog scatters.</summary>
    public Color Albedo
    {
      get => Get().Albedo;
      set { var data = Get(); data.Albedo = value; Set(data); }
    }

    /// <summary>Light given off per unit of density.</summary>
    public Color Emission
    {
      get => Get().Emission;
      set { var data = Get(); data.Emission = value; Set(data); }
    }

    /// <summary>Thins by e per 1 / HeightFalloff world units above the node, 0 is the same at every height.</summary>
    public float HeightFalloff
    {
      get => Get().HeightFalloff;
      set { var data = Get(); data.HeightFalloff = value; Set(data); }
    }

    /// <summary>0 to 1: the fraction of the shape, from its surface inward, over which the density fades in.</summary>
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
