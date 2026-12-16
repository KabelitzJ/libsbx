using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>
  /// Elevation/slope sampling against the active scene's terrain.
  /// Not a Component: there's exactly one terrain heightmap per scene in v1.
  /// </summary>
  public static class Terrain
  {

    /// <summary>(Re)generates the scene's terrain, replacing whatever a previous call generated.</summary>
    /// <param name="width">Samples along X.</param>
    /// <param name="depth">Samples along Z.</param>
    /// <param name="cellSize">World units between samples.</param>
    /// <param name="frequency">Noise frequency.</param>
    /// <param name="amplitude">Height range.</param>
    /// <param name="octaves">Noise octaves.</param>
    public static void Generate(uint width = 129, uint depth = 129, float cellSize = 1.0f, float frequency = 0.02f, float amplitude = 10.0f, uint octaves = 4)
    {
      unsafe { InternalCalls.Terrain_Generate(width, depth, cellSize, frequency, amplitude, octaves); }
    }

    /// <summary>
    /// (Re)builds the scene's terrain from a grayscale heightmap image (8- or 16-bit, one sample per pixel), path relative to the assets directory. heightScale is the height of a white pixel.
    /// False if the image can't be read.
    /// </summary>
    /// <param name="path">Path relative to the assets directory.</param>
    /// <param name="cellSize">World units between samples.</param>
    /// <param name="heightScale">Height of a white pixel.</param>
    /// <returns>False if the image cannot be read.</returns>
    public static bool Load(string path, float cellSize = 1.0f, float heightScale = 20.0f)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Terrain_Load(pathUtf8.View, cellSize, heightScale); }
    }

    /// <summary>Terrain height at a point.</summary>
    /// <param name="worldXZ">World X and Z.</param>
    /// <returns>The height, 0 without terrain.</returns>
    public static float SampleHeight(Vector2 worldXZ)
    {
      unsafe
      {
        float height;
        InternalCalls.Terrain_SampleHeight(&worldXZ, &height);
        return height;
      }
    }

    /// <summary>Terrain normal at a point.</summary>
    /// <param name="worldXZ">World X and Z.</param>
    /// <returns>The normal, +Y without terrain.</returns>
    public static Vector3 SampleNormal(Vector2 worldXZ)
    {
      unsafe
      {
        Vector3 normal;
        InternalCalls.Terrain_SampleNormal(&worldXZ, &normal);
        return normal;
      }
    }

  } // class Terrain

} // namespace Sbx.Core
