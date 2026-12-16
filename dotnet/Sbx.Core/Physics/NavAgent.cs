using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /// <summary>What a nav agent is doing.</summary>
  public enum NavAgentState
  {
    /// <summary>Not walking.</summary>
    Idle,
    /// <summary>Walking to its destination.</summary>
    Moving,
    /// <summary>No path to the destination was found.</summary>
    TargetUnreachable
  }

  /// <summary>Walks a node over the baked navmesh and avoids other agents.</summary>
  public class NavAgent : Component
  {

    /// <summary>
    /// Finds a path over the baked navmesh and starts walking there: see NavMesh.Bake.
    /// Returns false if there's no navmesh yet, or no path was found.
    /// </summary>
    /// <param name="target">Where to walk.</param>
    /// <returns>False if there is no navmesh yet or no path.</returns>
    public bool SetDestination(Vector3 target)
    {
      unsafe { return InternalCalls.NavAgent_SetDestination(UUID, &target); }
    }

    /// <summary>What the agent is doing.</summary>
    public NavAgentState State
    {
      get { unsafe { return (NavAgentState)InternalCalls.NavAgent_GetState(UUID); } }
    }

    /// <summary>Current velocity in world units per second.</summary>
    public Vector3 Velocity
    {
      get
      {
        Vector3 velocity;
        unsafe { InternalCalls.NavAgent_GetVelocity(UUID, &velocity); }
        return velocity;
      }
    }

    /// <summary>Straight-line distance from the agent's current position to its current destination.</summary>
    public float RemainingDistance
    {
      get
      {
        float distance;
        unsafe { InternalCalls.NavAgent_GetRemainingDistance(UUID, &distance); }
        return distance;
      }
    }

    /// <summary>Agent radius used for avoidance.</summary>
    public float Radius
    {
      get
      {
        float radius;
        unsafe { InternalCalls.NavAgent_GetRadius(UUID, &radius); }
        return radius;
      }
      set
      {
        unsafe { InternalCalls.NavAgent_SetRadius(UUID, value); }
      }
    }

    /// <summary>Used to vertically cull crowd neighbors: two agents whose height gap exceeds half the sum of their heights are never treated as colliding, even if close in X/Z (e.g. one on a ramp above the other).</summary>
    public float Height
    {
      get
      {
        float height;
        unsafe { InternalCalls.NavAgent_GetHeight(UUID, &height); }
        return height;
      }
      set
      {
        unsafe { InternalCalls.NavAgent_SetHeight(UUID, value); }
      }
    }

    /// <summary>How far above the sampled navmesh surface this node's own pivot should sit: half the height for a capsule centered on its own origin, 0 for a foot-pivoted model.</summary>
    public float BaseOffset
    {
      get
      {
        float baseOffset;
        unsafe { InternalCalls.NavAgent_GetBaseOffset(UUID, &baseOffset); }
        return baseOffset;
      }
      set
      {
        unsafe { InternalCalls.NavAgent_SetBaseOffset(UUID, value); }
      }
    }

    /// <summary>Top speed in world units per second.</summary>
    public float Speed
    {
      get
      {
        float speed;
        unsafe { InternalCalls.NavAgent_GetSpeed(UUID, &speed); }
        return speed;
      }
      set
      {
        unsafe { InternalCalls.NavAgent_SetSpeed(UUID, value); }
      }
    }

    /// <summary>In world units per second squared.</summary>
    public float Acceleration
    {
      get
      {
        float acceleration;
        unsafe { InternalCalls.NavAgent_GetAcceleration(UUID, &acceleration); }
        return acceleration;
      }
      set
      {
        unsafe { InternalCalls.NavAgent_SetAcceleration(UUID, value); }
      }
    }

    /// <summary>Whether the agent turns its node to face where it walks (its -Z axis); turn it off to turn the node from a script.</summary>
    public bool UpdateRotation
    {
      get { unsafe { return InternalCalls.NavAgent_GetUpdateRotation(UUID); } }
      set { unsafe { InternalCalls.NavAgent_SetUpdateRotation(UUID, value); } }
    }

  } // class NavAgent

} // namespace Sbx.Core.Physics
