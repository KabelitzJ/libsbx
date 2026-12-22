using System;
using System.Collections.Generic;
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

    /// <summary>
    /// Sends several agents to their own targets along one shared route.
    /// The agent nearest to the center of its subgroup searches a path, and the others merge into it and follow it to the end, so the group passes an obstacle on one side instead of splitting.
    /// Agents with different profiles or filters form separate subgroups, each with its own route.
    /// </summary>
    /// <param name="agents">The agents to send.</param>
    /// <param name="targets">One target per agent, for example the slots of a formation, or a single target that all of them use.</param>
    /// <returns>How many agents were given a path.</returns>
    /// <exception cref="ArgumentException">The targets are neither one nor one per agent.</exception>
    public static int MoveGroup(IReadOnlyList<NavAgent> agents, IReadOnlyList<Vector3> targets)
    {
      if (targets.Count != 1 && targets.Count != agents.Count)
      {
        throw new ArgumentException("Give one target or one per agent.", nameof(targets));
      }

      if (agents.Count == 0)
      {
        return 0;
      }

      var ids = new ulong[agents.Count];
      var points = new Vector3[targets.Count];

      for (var i = 0; i < ids.Length; i++)
      {
        ids[i] = agents[i].UUID;
      }

      for (var i = 0; i < points.Length; i++)
      {
        points[i] = targets[i];
      }

      unsafe
      {
        fixed (ulong* idPointer = ids)
        fixed (Vector3* targetPointer = points)
        {
          return InternalCalls.Nav_MoveGroup(idPointer, ids.Length, targetPointer, points.Length);
        }
      }
    }

    /// <summary>What the agent is doing.</summary>
    public NavAgentState State
    {
      get { unsafe { return (NavAgentState)InternalCalls.NavAgent_GetState(UUID); } }
    }

    /// <summary>
    /// Current velocity in world units per second.
    /// Setting it gives an agent at rest a heading: with a turn limit it can then only swing away from that heading instead of setting off in any direction.
    /// </summary>
    public Vector3 Velocity
    {
      get
      {
        Vector3 velocity;
        unsafe { InternalCalls.NavAgent_GetVelocity(UUID, &velocity); }
        return velocity;
      }
      set { unsafe { InternalCalls.NavAgent_SetVelocity(UUID, &value); } }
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


    /// <summary>Which agent profile, and so which baked navmesh, the agent walks on. An id without a baked navmesh leaves the agent idle and logs a warning. See <see cref="NavMesh.BakeProfiles"/>.</summary>
    public int Profile
    {
      get { unsafe { return InternalCalls.NavAgent_GetProfile(UUID); } }
      set { unsafe { InternalCalls.NavAgent_SetProfile(UUID, value); } }
    }

    /// <summary>Which path cost filter slot the agent plans with, 0 to 7. See <see cref="NavMesh.SetAreaCost"/>.</summary>
    public int FilterIndex
    {
      get { unsafe { return InternalCalls.NavAgent_GetFilterIndex(UUID); } }
      set { unsafe { InternalCalls.NavAgent_SetFilterIndex(UUID, value); } }
    }

    /// <summary>Agents with the same nonzero group never push each other apart, so a squad can stand close together. 0 means no group.</summary>
    public int Group
    {
      get { unsafe { return InternalCalls.NavAgent_GetGroup(UUID); } }
      set { unsafe { InternalCalls.NavAgent_SetGroup(UUID, value); } }
    }

    /// <summary>An agent is only pushed aside by agents of equal or higher priority, and it pushes lower ones out of its way.</summary>
    public int Priority
    {
      get { unsafe { return InternalCalls.NavAgent_GetPriority(UUID); } }
      set { unsafe { InternalCalls.NavAgent_SetPriority(UUID, value); } }
    }

    /// <summary>Upper bound on the speed in world units per second, 0 or less for none. It may be changed every frame, for example to hold a group at its slowest member's pace.</summary>
    public float SpeedCap
    {
      get
      {
        float value;
        unsafe { InternalCalls.NavAgent_GetSpeedCap(UUID, &value); }
        return value;
      }
      set { unsafe { InternalCalls.NavAgent_SetSpeedCap(UUID, value); } }
    }

    /// <summary>
    /// How strongly the agent stays with the rest of its group, 0 to 1, 0 for none. It only has an effect while <see cref="Group"/> is not 0.
    /// Send a group along one route with <see cref="MoveGroup"/>.
    /// An agent that gets more than <see cref="CohesionRadius"/> ahead of the center of its moving group slows down, so the group does not stretch out.
    /// </summary>
    public float Cohesion
    {
      get
      {
        float value;
        unsafe { InternalCalls.NavAgent_GetCohesion(UUID, &value); }
        return value;
      }
      set { unsafe { InternalCalls.NavAgent_SetCohesion(UUID, value); } }
    }

    /// <summary>Distance in meters from the center of the group up to which <see cref="Cohesion"/> has no effect.</summary>
    public float CohesionRadius
    {
      get
      {
        float value;
        unsafe { InternalCalls.NavAgent_GetCohesionRadius(UUID, &value); }
        return value;
      }
      set { unsafe { InternalCalls.NavAgent_SetCohesionRadius(UUID, value); } }
    }

    /// <summary>
    /// Tightest turn in world units the agent can drive at speed, 0 for no limit.
    /// The heading changes by at most speed divided by this per second, on top of <see cref="MaxTurnRate"/>, so a fast wheeled vehicle swings wide and a slow one turns tighter.
    /// </summary>
    public float MinTurnRadius
    {
      get
      {
        float value;
        unsafe { InternalCalls.NavAgent_GetMinTurnRadius(UUID, &value); }
        return value;
      }
      set { unsafe { InternalCalls.NavAgent_SetMinTurnRadius(UUID, value); } }
    }

    /// <summary>Largest heading change in degrees per second, 0 for no limit. Vehicles set this so they cannot turn on the spot while moving.</summary>
    public float MaxTurnRate
    {
      get
      {
        float value;
        unsafe { InternalCalls.NavAgent_GetMaxTurnRate(UUID, &value); }
        return value;
      }
      set { unsafe { InternalCalls.NavAgent_SetMaxTurnRate(UUID, value); } }
    }

    /// <summary>Distance in world units before a path corner at which the agent starts rounding it, 0 to steer straight at corners.</summary>
    public float CornerSmoothing
    {
      get
      {
        float value;
        unsafe { InternalCalls.NavAgent_GetCornerSmoothing(UUID, &value); }
        return value;
      }
      set { unsafe { InternalCalls.NavAgent_SetCornerSmoothing(UUID, value); } }
    }

    /// <summary>
    /// Whether the agent follows <see cref="SetFollowGoal"/> instead of a one time destination.
    /// A following agent keeps its path ending at the goal without searching again as long as the goal can be reached by walking from the old end of the path.
    /// </summary>
    public bool Following
    {
      get { unsafe { return InternalCalls.NavAgent_GetFollowing(UUID); } }
      set { unsafe { InternalCalls.NavAgent_SetFollowing(UUID, value); } }
    }

    /// <summary>Sets the point a following agent walks to. Call it every frame while <see cref="Following"/> is on. The point is clamped to the navmesh.</summary>
    /// <param name="goal">World space point.</param>
    public void SetFollowGoal(Vector3 goal)
    {
      unsafe { InternalCalls.NavAgent_SetFollowGoal(UUID, &goal); }
    }

  } // class NavAgent

} // namespace Sbx.Core.Physics
