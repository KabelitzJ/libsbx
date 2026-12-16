using System.Runtime.InteropServices;
using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /// <summary>Sides of a character controller that touched something.</summary>
  [Flags]
  public enum CollisionFlags : byte
  {
    /// <summary>Nothing was touched.</summary>
    None  = 0,
    /// <summary>The bottom.</summary>
    Below = 1 << 0,
    /// <summary>The top.</summary>
    Above = 1 << 1,
    /// <summary>The sides.</summary>
    Sides = 1 << 2
  } // enum CollisionFlags

  /// <summary>The whole configuration of a CharacterController.</summary>
  [StructLayout(LayoutKind.Sequential)]
  public struct CharacterControllerSettings
  {
    /// <summary>Capsule height including both caps.</summary>
    public float Height;
    /// <summary>Capsule radius.</summary>
    public float Radius;
    /// <summary>Gap kept between the capsule and what it touches.</summary>
    public float SkinWidth;
    /// <summary>Degrees, steeper surfaces are walls.</summary>
    public float SlopeLimit;
    /// <summary>The tallest step it walks up.</summary>
    public float StepOffset;
    /// <summary>Moves shorter than this are ignored.</summary>
    public float MinMoveDistance;
    /// <summary>The capsule's center relative to the node, in world axes.</summary>
    public Vector3 Center;
  } // struct CharacterControllerSettings

  /// <summary>
  /// A kinematic, always-upright capsule moved only by Move/SimpleMove: it slides along walls, climbs steps and slopes up to its limits and snaps down stairs.
  /// Rigidbodies are pushed off it; it is never pushed back.
  /// Each surface a move runs into calls OnControllerColliderHit on this node's scripts.
  /// Move it from FixedUpdate, once per step, alongside the physics it collides with.
  /// </summary>
  public class CharacterController : Component
  {

    /// <summary>The whole configuration, as a copy: read, change, assign back.</summary>
    public CharacterControllerSettings Settings
    {
      get
      {
        CharacterControllerSettings value;
        unsafe { InternalCalls.CharacterController_GetSettings(UUID, &value); }
        return value;
      }
      set
      {
        unsafe { InternalCalls.CharacterController_SetSettings(UUID, &value); }
      }
    }

    /// <summary>Capsule height including both caps.</summary>
    public float Height
    {
      get => Settings.Height;
      set { var settings = Settings; settings.Height = value; Settings = settings; }
    }

    /// <summary>Capsule radius.</summary>
    public float Radius
    {
      get => Settings.Radius;
      set { var settings = Settings; settings.Radius = value; Settings = settings; }
    }

    /// <summary>Degrees, steeper surfaces are walls.</summary>
    public float SlopeLimit
    {
      get => Settings.SlopeLimit;
      set { var settings = Settings; settings.SlopeLimit = value; Settings = settings; }
    }

    /// <summary>The tallest step it walks up.</summary>
    public float StepOffset
    {
      get => Settings.StepOffset;
      set { var settings = Settings; settings.StepOffset = value; Settings = settings; }
    }

    /// <summary>Gap kept between the capsule and what it touches.</summary>
    public float SkinWidth
    {
      get => Settings.SkinWidth;
      set { var settings = Settings; settings.SkinWidth = value; Settings = settings; }
    }

    /// <summary>The capsule's center relative to the node, in world axes.</summary>
    public Vector3 Center
    {
      get => Settings.Center;
      set { var settings = Settings; settings.Center = value; Settings = settings; }
    }

    /// <summary>Whether the last move ended standing on walkable ground.</summary>
    public bool IsGrounded
    {
      get { unsafe { return InternalCalls.CharacterController_GetIsGrounded(UUID); } }
    }

    /// <summary>Which sides the last move touched.</summary>
    public CollisionFlags Flags
    {
      get { unsafe { return (CollisionFlags)InternalCalls.CharacterController_GetFlags(UUID); } }
    }

    /// <summary>The last move's actual motion per second, after collisions.</summary>
    public Vector3 Velocity
    {
      get
      {
        Vector3 velocity;
        unsafe { InternalCalls.CharacterController_GetVelocity(UUID, &velocity); }
        return velocity;
      }
    }

    /// <summary>
    /// Moves by a displacement right away, without gravity.
    /// Scale by Time.FixedDeltaTime yourself.
    /// </summary>
    /// <param name="displacement">World units to move.</param>
    /// <returns>The sides that touched something.</returns>
    public CollisionFlags Move(Vector3 displacement)
    {
      unsafe { return (CollisionFlags)InternalCalls.CharacterController_Move(UUID, &displacement); }
    }

    /// <summary>
    /// Moves at speed (m/s) for one fixed step, ignoring its vertical part and applying gravity while airborne.
    /// Returns IsGrounded.
    /// </summary>
    /// <param name="speed">Desired velocity in meters per second.</param>
    /// <returns>Whether the controller is grounded.</returns>
    public bool SimpleMove(Vector3 speed)
    {
      unsafe { return InternalCalls.CharacterController_SimpleMove(UUID, &speed); }
    }

  } // class CharacterController

  /// <summary>A surface a CharacterController ran into during Move/SimpleMove.</summary>
  public readonly struct ControllerColliderHit
  {

    /// <summary>The node that was hit.</summary>
    public Node Other { get; }
    /// <summary>World space contact point.</summary>
    public Vector3 Point { get; }
    /// <summary>Surface normal at the contact.</summary>
    public Vector3 Normal { get; }
    /// <summary>Direction the controller was moving.</summary>
    public Vector3 MoveDirection { get; }
    /// <summary>Length of that move.</summary>
    public float MoveLength { get; }

    /// <summary>Creates a hit description, the engine does this for you.</summary>
    /// <param name="other">The other node.</param>
    /// <param name="point">World space point.</param>
    /// <param name="normal">Surface normal.</param>
    /// <param name="moveDirection">Direction of the move.</param>
    /// <param name="moveLength">Length of the move.</param>
    public ControllerColliderHit(Node other, Vector3 point, Vector3 normal, Vector3 moveDirection, float moveLength)
    {
      Other = other;
      Point = point;
      Normal = normal;
      MoveDirection = moveDirection;
      MoveLength = moveLength;
    }

  } // struct ControllerColliderHit

} // namespace Sbx.Core.Physics
