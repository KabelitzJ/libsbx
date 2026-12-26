using System;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>
  /// The active scene's terrain: one grid of height samples centered on the world origin, drawn in more detail near the cameras than far away, and solid for physics.
  /// Not a Component: there is one terrain at a time.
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

    /// <summary>(Re)builds the scene's terrain from height samples, replacing any previous terrain.</summary>
    /// <param name="width">Samples along X, at least 2.</param>
    /// <param name="depth">Samples along Z, at least 2.</param>
    /// <param name="cellSize">World units between samples, above 0.</param>
    /// <param name="heights">World heights, row by row along X, starting at the corner with the lowest X and Z.</param>
    /// <returns>False if the size is invalid; the previous terrain then stays.</returns>
    /// <exception cref="ArgumentException">heights does not hold width * depth values.</exception>
    public static bool Create(int width, int depth, float cellSize, ReadOnlySpan<float> heights)
    {
      CheckLength(width, depth, heights.Length);

      unsafe
      {
        fixed (float* heightsPtr = heights)
        {
          return InternalCalls.Terrain_Create((uint)width, (uint)depth, cellSize, heightsPtr);
        }
      }
    }

    /// <summary>
    /// Replaces a rectangle of height samples.
    /// SampleHeight and physics see the change at once, the drawn ground follows in the same frame, and a baked navmesh keeps the old ground.
    /// </summary>
    /// <param name="x">First sample along X.</param>
    /// <param name="z">First sample along Z.</param>
    /// <param name="width">Samples along X.</param>
    /// <param name="depth">Samples along Z.</param>
    /// <param name="heights">World heights, row by row along X.</param>
    /// <returns>False, changing nothing, without terrain or if the rectangle leaves the grid.</returns>
    /// <exception cref="ArgumentException">heights does not hold width * depth values.</exception>
    public static bool SetHeights(int x, int z, int width, int depth, ReadOnlySpan<float> heights)
    {
      CheckLength(width, depth, heights.Length);

      if (x < 0 || z < 0)
      {
        return false;
      }

      unsafe
      {
        fixed (float* heightsPtr = heights)
        {
          return InternalCalls.Terrain_SetHeights((uint)x, (uint)z, (uint)width, (uint)depth, heightsPtr);
        }
      }
    }

    /// <summary>Copies a rectangle of height samples.</summary>
    /// <param name="x">First sample along X.</param>
    /// <param name="z">First sample along Z.</param>
    /// <param name="width">Samples along X.</param>
    /// <param name="depth">Samples along Z.</param>
    /// <param name="heights">Receives the world heights, row by row along X.</param>
    /// <returns>False, writing nothing, without terrain or if the rectangle leaves the grid.</returns>
    /// <exception cref="ArgumentException">heights does not hold width * depth values.</exception>
    public static bool GetHeights(int x, int z, int width, int depth, Span<float> heights)
    {
      CheckLength(width, depth, heights.Length);

      if (x < 0 || z < 0)
      {
        return false;
      }

      unsafe
      {
        fixed (float* heightsPtr = heights)
        {
          return InternalCalls.Terrain_GetHeights((uint)x, (uint)z, (uint)width, (uint)depth, heightsPtr);
        }
      }
    }

    /// <summary>Samples along X, 0 without terrain.</summary>
    public static int Width => GetSize().Width;

    /// <summary>Samples along Z, 0 without terrain.</summary>
    public static int Depth => GetSize().Depth;

    /// <summary>World units between samples, 0 without terrain.</summary>
    public static float CellSize => GetSize().CellSize;

    /// <summary>
    /// Sets the material the whole terrain draws with. Its first UV set runs from 0 to 1 across the terrain.
    /// Rebuilding the terrain goes back to the default material, so call this after Create, Load or Generate.
    /// </summary>
    /// <param name="material">The material, or null for the default one.</param>
    public static void SetMaterial(Material? material)
    {
      unsafe { InternalCalls.Terrain_SetMaterial(material?.UUID ?? 0ul); }
    }

    /// <summary>
    /// How far the drawn surface may be off the real heights, in pixels on screen, 1 by default and at least 0.1. The project's LOD Bias divides it.
    /// Higher draws fewer triangles, but flattens small shapes far away, such as narrow river beds. SampleHeight and collisions stay exact.
    /// Rebuilding the terrain goes back to the default, so set this after Create, Load or Generate.
    /// </summary>
    public static float PixelError
    {
      get { unsafe { return InternalCalls.Terrain_GetPixelError(); } }
      set { unsafe { InternalCalls.Terrain_SetPixelError(value); } }
    }

    private static (int Width, int Depth, float CellSize) GetSize()
    {
      unsafe
      {
        uint width;
        uint depth;
        float cellSize;
        InternalCalls.Terrain_GetSize(&width, &depth, &cellSize);
        return ((int)width, (int)depth, cellSize);
      }
    }

    private static void CheckLength(int width, int depth, int length)
    {
      if (width < 0 || depth < 0 || (long)width * depth != length)
      {
        throw new ArgumentException($"heights holds {length} values, but {width} x {depth} are needed");
      }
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
