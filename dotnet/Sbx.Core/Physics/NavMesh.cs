using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /// <summary>Baking and queries for the navigation mesh.</summary>
  public static class NavMesh
  {

    /// <summary>Bakes the navmesh from the active scene's static geometry, replacing any earlier one.</summary>
    /// <returns>False if no usable polygons came out, e.g. without static colliders.</returns>
    public static bool Bake(
      float agentRadius = 0.3f,
      float agentHeight = 1.8f,
      float agentMaxSlope = 45.0f,
      float agentMaxClimb = 0.4f,
      float cellSize = 0.2f,
      float cellHeight = 0.2f,
      float regionMinSize = 8.0f,
      float regionMergeSize = 20.0f,
      float edgeMaxLength = 12.0f,
      float edgeMaxError = 1.3f,
      int vertsPerPoly = 6)
    {
      unsafe
      {
        return InternalCalls.Nav_Bake(agentRadius, agentHeight, agentMaxSlope, agentMaxClimb, cellSize, cellHeight, regionMinSize, regionMergeSize, edgeMaxLength, edgeMaxError, vertsPerPoly);
      }
    }

    /// <summary>Whether a navmesh has been baked.</summary>
    public static bool HasNavMesh
    {
      get
      {
        unsafe
        {
          return InternalCalls.Nav_HasNavMesh();
        }
      }
    }

    /// <summary>The closest point on the navmesh to a point.</summary>
    /// <param name="point">World space point.</param>
    /// <param name="result">The closest point, or the input point when there is no navmesh.</param>
    /// <param name="profile">The agent profile whose navmesh to sample.</param>
    /// <returns>False if there is no navmesh or no such profile.</returns>
    public static bool SamplePosition(Vector3 point, out Vector3 result, int profile = 0)
    {
      unsafe
      {
        Vector3 sampled;

        var found = InternalCalls.Nav_SamplePosition(&point, profile, &sampled);

        result = found ? sampled : point;

        return found;
      }
    }

    /// <summary>The area of the navmesh polygon nearest to a point, for example mud or road under a unit.</summary>
    /// <param name="point">World position in meters.</param>
    /// <param name="profile">The agent profile whose navmesh to ask.</param>
    /// <returns>The area id, 0 to 63, or -1 if there is no navmesh, no such profile or no polygon.</returns>
    public static int GetAreaAt(Vector3 point, int profile = 0)
    {
      unsafe { return InternalCalls.Nav_GetAreaAt(&point, profile); }
    }

    /// <summary>The cost that forbids an area in <see cref="SetAreaCost"/>.</summary>
    public const float Forbidden = float.PositiveInfinity;

    /// <summary>
    /// Bakes one navmesh per agent profile from the active scene's static geometry, replacing any earlier ones.
    /// Profile 0 is what <see cref="NavAgent.Profile"/> defaults to.
    /// </summary>
    /// <param name="profiles">The settings of each profile, indexed by profile id. At most 16.</param>
    /// <returns>False if no profiles were given or no usable polygons came out.</returns>
    public static bool BakeProfiles(params NavProfile[] profiles)
    {
      if (profiles == null || profiles.Length == 0)
      {
        return false;
      }

      unsafe
      {
        fixed (NavProfile* pointer = profiles)
        {
          return InternalCalls.Nav_BakeProfiles(pointer, profiles.Length);
        }
      }
    }

    /// <summary>How many agent profiles have a baked navmesh, 0 without one.</summary>
    public static int ProfileCount
    {
      get { unsafe { return InternalCalls.Nav_GetProfileCount(); } }
    }

    /// <summary>
    /// Finds a path between two points and writes its corners into a buffer you keep, so a call allocates nothing.
    /// </summary>
    /// <param name="start">World space start. It is moved to the nearest point on the navmesh.</param>
    /// <param name="end">World space end. It is moved to the nearest point on the navmesh.</param>
    /// <param name="corners">Receives the corners, the first at the start and the last at the end. Needs room for at least 2.</param>
    /// <param name="profile">The agent profile to plan for.</param>
    /// <param name="filter">The path cost filter slot, 0 to 7.</param>
    /// <returns>How many corners were written, or -1 if there is no path.</returns>
    public static int FindPath(Vector3 start, Vector3 end, Vector3[] corners, int profile = 0, int filter = 0)
    {
      if (corners == null || corners.Length < 2)
      {
        return -1;
      }

      unsafe
      {
        fixed (Vector3* pointer = corners)
        {
          return InternalCalls.Nav_FindPath(&start, &end, profile, filter, pointer, corners.Length);
        }
      }
    }

    /// <summary>Walks a straight line over the navmesh and reports where it is blocked.</summary>
    /// <param name="start">World space start.</param>
    /// <param name="end">World space end.</param>
    /// <param name="hit">Where the line stops, or the end if nothing blocks it.</param>
    /// <param name="profile">The agent profile whose navmesh to use.</param>
    /// <param name="filter">The path cost filter slot, 0 to 7. Forbidden areas block the line.</param>
    /// <returns>True if the line is blocked before the end.</returns>
    public static bool Raycast(Vector3 start, Vector3 end, out Vector3 hit, int profile = 0, int filter = 0)
    {
      unsafe
      {
        Vector3 point;

        var blocked = InternalCalls.Nav_Raycast(&start, &end, profile, filter, &point);

        hit = blocked ? point : end;

        return blocked;
      }
    }

    /// <summary>Moves a point toward another one but never off the navmesh.</summary>
    /// <param name="start">World space start. Must be near the navmesh.</param>
    /// <param name="end">World space point to move toward.</param>
    /// <param name="result">Where the point ends up, or the start if there is no navmesh.</param>
    /// <param name="profile">The agent profile whose navmesh to use.</param>
    /// <param name="filter">The path cost filter slot, 0 to 7.</param>
    /// <returns>False if there is no navmesh, no such profile, or the start is not near the navmesh.</returns>
    public static bool MoveAlongSurface(Vector3 start, Vector3 end, out Vector3 result, int profile = 0, int filter = 0)
    {
      unsafe
      {
        Vector3 moved;

        var found = InternalCalls.Nav_MoveAlongSurface(&start, &end, profile, filter, &moved);

        result = found ? moved : start;

        return found;
      }
    }

    /// <summary>
    /// Adds a solid cylinder that blocks every profile baked with <see cref="NavProfile.RuntimeObstacles"/>.
    /// The tiles under it rebuild in the background, so the change shows up a few frames later.
    /// </summary>
    /// <param name="center">World space middle of the cylinder.</param>
    /// <param name="radius">Radius in meters.</param>
    /// <param name="height">Full height in meters.</param>
    /// <returns>A handle for <see cref="RemoveObstacle"/>, or 0 if no profile was baked with runtime obstacles. A rebake or scene load drops all obstacles.</returns>
    public static uint AddCylinderObstacle(Vector3 center, float radius, float height)
    {
      unsafe
      {
        var halfExtents = new Vector3(radius, height * 0.5f, 0.0f);

        return InternalCalls.Nav_AddObstacle(0, &center, &halfExtents, 0.0f);
      }
    }

    /// <summary>Adds a solid box that blocks every profile baked with <see cref="NavProfile.RuntimeObstacles"/>.</summary>
    /// <param name="center">World space middle of the box.</param>
    /// <param name="halfExtents">Half the size along each of the box's own axes, in meters.</param>
    /// <param name="yaw">Rotation around the up axis in radians.</param>
    /// <returns>A handle for <see cref="RemoveObstacle"/>, or 0 if no profile was baked with runtime obstacles.</returns>
    public static uint AddBoxObstacle(Vector3 center, Vector3 halfExtents, float yaw = 0.0f)
    {
      unsafe
      {
        return InternalCalls.Nav_AddObstacle(1, &center, &halfExtents, yaw);
      }
    }

    /// <summary>Removes an obstacle again and reopens the tiles under it.</summary>
    /// <param name="handle">The handle an Add method returned.</param>
    /// <returns>False if there is no such obstacle.</returns>
    public static bool RemoveObstacle(uint handle)
    {
      unsafe { return InternalCalls.Nav_RemoveObstacle(handle); }
    }

    /// <summary>Tiles waiting for a rebuild after obstacle changes. 0 means every change is in effect.</summary>
    public static int PendingTiles
    {
      get { unsafe { return InternalCalls.Nav_GetPendingTiles(); } }
    }

    /// <summary>Sets what walking through an area costs in one path cost filter.</summary>
    /// <param name="filter">The filter slot, 0 to 7. Agents choose theirs with <see cref="NavAgent.FilterIndex"/>.</param>
    /// <param name="area">The area id, 0 to 63.</param>
    /// <param name="cost">Cost per unit of distance, above 0. 1 is the default and <see cref="Forbidden"/> keeps agents out of the area.</param>
    /// <returns>False if the filter or area is out of range or the cost is not above 0.</returns>
    public static bool SetAreaCost(int filter, int area, float cost)
    {
      unsafe { return InternalCalls.Nav_SetAreaCost(filter, area, cost); }
    }

  } // class NavMesh

} // namespace Sbx.Core.Physics
