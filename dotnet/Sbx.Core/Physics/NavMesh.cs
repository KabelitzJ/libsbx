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
    /// <returns>False if there is no navmesh.</returns>
    public static bool SamplePosition(Vector3 point, out Vector3 result)
    {
      unsafe
      {
        Vector3 sampled;

        var found = InternalCalls.Nav_SamplePosition(&point, &sampled);

        result = found ? sampled : point;

        return found;
      }
    }

  } // class NavMesh

} // namespace Sbx.Core.Physics
