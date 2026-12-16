using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /// <summary>How a fast body is checked for collisions.</summary>
  public enum CollisionDetectionMode : uint
  {
    /// <summary>Overlaps are found after moving; fast bodies can pass through thin geometry.</summary>
    Discrete = 0,
    /// <summary>Fast dynamic bodies are swept against static geometry each step and stopped at the first hit.</summary>
    Continuous = 1,
  }

  /// <summary>Lets the physics simulation move a node.</summary>
  public class Rigidbody : Component
  {

    /// <summary>In world units per second.</summary>
    public Vector3 LinearVelocity
    {
      get
      {
        Vector3 velocity;
        unsafe { InternalCalls.Rigidbody_GetLinearVelocity(UUID, &velocity); }
        return velocity;
      }
      set
      {
        unsafe { InternalCalls.Rigidbody_SetLinearVelocity(UUID, &value); }
      }
    }

    /// <summary>In radians per second.</summary>
    public Vector3 AngularVelocity
    {
      get
      {
        Vector3 velocity;
        unsafe { InternalCalls.Rigidbody_GetAngularVelocity(UUID, &velocity); }
        return velocity;
      }
      set
      {
        unsafe { InternalCalls.Rigidbody_SetAngularVelocity(UUID, &value); }
      }
    }

    /// <summary>In kilograms. 0 means immovable, which is what static and kinematic bodies report.</summary>
    public float Mass
    {
      get
      {
        float mass;
        unsafe { InternalCalls.Rigidbody_GetMass(UUID, &mass); }
        return mass;
      }
      set
      {
        unsafe { InternalCalls.Rigidbody_SetMass(UUID, value); }
      }
    }

    /// <summary>Use Continuous for bullets and other fast, small bodies that must not tunnel through walls.</summary>
    public CollisionDetectionMode CollisionDetection
    {
      get { unsafe { return (CollisionDetectionMode)InternalCalls.Rigidbody_GetCollisionDetection(UUID); } }
      set { unsafe { InternalCalls.Rigidbody_SetCollisionDetection(UUID, (uint)value); } }
    }

    /// <summary>Multiplies gravity for this body, 0 disables it.</summary>
    public float GravityScale
    {
      get
      {
        float scale;
        unsafe { InternalCalls.Rigidbody_GetGravityScale(UUID, &scale); }
        return scale;
      }
      set
      {
        unsafe { InternalCalls.Rigidbody_SetGravityScale(UUID, value); }
      }
    }

    /// <summary>Adds a force for this physics step only, so call it every OnFixedUpdate it should act.</summary>
    /// <param name="force">The force in newtons.</param>
    public void AddForce(Vector3 force)
    {
      unsafe { InternalCalls.Rigidbody_AddForce(UUID, &force); }
    }

    /// <summary>Adds a torque for this physics step only.</summary>
    /// <param name="torque">The torque in newton meters.</param>
    public void AddTorque(Vector3 torque)
    {
      unsafe { InternalCalls.Rigidbody_AddTorque(UUID, &torque); }
    }

  } // class Rigidbody

} // namespace Sbx.Core.Physics
