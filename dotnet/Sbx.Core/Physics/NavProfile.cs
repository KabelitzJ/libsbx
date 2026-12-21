using System.Runtime.InteropServices;

namespace Sbx.Core.Physics
{

  /// <summary>
  /// The bake settings of one agent profile. Each profile gets its own navmesh, so agents of different sizes plan on different meshes.
  /// Create one with <c>new NavProfile()</c> for the defaults and change what differs.
  /// </summary>
  [StructLayout(LayoutKind.Sequential)]
  public struct NavProfile
  {

    /// <summary>The defaults for a person sized agent.</summary>
    public static NavProfile Default => new NavProfile
    {
      AgentRadius = 0.3f,
      AgentHeight = 1.8f,
      AgentMaxSlope = 45.0f,
      AgentMaxClimb = 0.4f,
      CellSize = 0.2f,
      CellHeight = 0.2f,
      RegionMinSize = 8.0f,
      RegionMergeSize = 20.0f,
      EdgeMaxLength = 12.0f,
      EdgeMaxError = 1.3f,
      VertsPerPoly = 6,
      TileSize = 64.0f,
      RuntimeObstacles = 0
    };

    /// <summary>Radius of the agent in meters. Walls stay at least this far away.</summary>
    public float AgentRadius;

    /// <summary>Height of the agent in meters.</summary>
    public float AgentHeight;

    /// <summary>Steepest slope the agent walks, in degrees.</summary>
    public float AgentMaxSlope;

    /// <summary>Tallest step the agent climbs, in meters.</summary>
    public float AgentMaxClimb;

    /// <summary>Width of a voxel in meters. Smaller is more exact and slower to bake.</summary>
    public float CellSize;

    /// <summary>Height of a voxel in meters.</summary>
    public float CellHeight;

    /// <summary>Walkable regions smaller than this (in meters per side) are dropped.</summary>
    public float RegionMinSize;

    /// <summary>Regions smaller than this (in meters per side) are merged into a neighbor.</summary>
    public float RegionMergeSize;

    /// <summary>Longest polygon edge along a border, in meters.</summary>
    public float EdgeMaxLength;

    /// <summary>How far an outline may stray from the voxels, in cells.</summary>
    public float EdgeMaxError;

    /// <summary>Most vertices of a navmesh polygon, 3 to 6.</summary>
    public int VertsPerPoly;

    /// <summary>Side length of a tile in meters, 0 for one tile.</summary>
    public float TileSize;

    /// <summary>Nonzero keeps the level's walkable triangles with this profile so obstacles can block it at runtime. Costs memory in proportion to the triangle count.</summary>
    public int RuntimeObstacles;

  } // struct NavProfile

} // namespace Sbx.Core.Physics
