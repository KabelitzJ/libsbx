using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  /// <summary>A node's position, rotation and scale, relative to its parent.</summary>
	public class Transform : Component
	{

    /// <summary>Position relative to the parent.</summary>
    public Vector3 Position
    {
      get
      {
        Vector3 position;
        unsafe { InternalCalls.Transform_GetPosition(UUID, &position); }
        return position;
      }
      set
      {
        unsafe { InternalCalls.Transform_SetPosition(UUID, &value); }
      }
    }

    /// <summary>Position in world space.</summary>
    public Vector3 WorldPosition
    {
      get
      {
        Vector3 position;
        unsafe { InternalCalls.Transform_GetWorldPosition(UUID, &position); }
        return position;
      }
    }

    /// <summary>Rotation relative to the parent.</summary>
    public Quaternion Rotation
    {
      get
      {
        Quaternion rotation;
        unsafe { InternalCalls.Transform_GetRotation(UUID, &rotation); }
        return rotation;
      }
      set
      {
        unsafe { InternalCalls.Transform_SetRotation(UUID, &value); }
      }
    }

    /// <summary>The node's +X axis.</summary>
    public Vector3 Right
    {
      get
      {
        Vector3 right;
        unsafe { InternalCalls.Transform_GetRight(UUID, &right); }
        return right;
      }
    }

    /// <summary>The node's -Z axis.</summary>
    public Vector3 Forward
    {
      get
      {
        Vector3 forward;
        unsafe { InternalCalls.Transform_GetForward(UUID, &forward); }
        return forward;
      }
    }

    /// <summary>The node's +Y axis.</summary>
    public Vector3 Up
    {
      get
      {
        Vector3 up;
        unsafe { InternalCalls.Transform_GetUp(UUID, &up); }
        return up;
      }
    }

    /// <summary>Scale relative to the parent.</summary>
    public Vector3 Scale
    {
      get
      {
        Vector3 scale;
        unsafe { InternalCalls.Transform_GetScale(UUID, &scale); }
        return scale;
      }
      set
      {
        unsafe { InternalCalls.Transform_SetScale(UUID, &value); }
      }
    }

    /// <summary>Turns the node to face a point.</summary>
    /// <param name="target">The point.</param>
    public void LookAt(Vector3 target)
    {
      unsafe { InternalCalls.Transform_LookAt(UUID, &target); }
    }

    /// <inheritdoc/>
    public override bool Equals(object? obj) {
      return obj is Transform other && Equals(other);
    }

    /// <inheritdoc/>
		public bool Equals(Transform? other)     {
      if (other is null) { return false; }
      return Position == other.Position && Rotation == other.Rotation && Scale == other.Scale;
    }

    /// <inheritdoc/>
		public override int GetHashCode()     {
      return (Position, Rotation, Scale).GetHashCode();
    }

    /// <summary>Whether both refer to the same node's transform, or both are null.</summary>
    /// <param name="left">Left value.</param>
    /// <param name="right">Right value.</param>
    /// <returns>True if so.</returns>
		public static bool operator ==(Transform? left, Transform? right)     {
      if (ReferenceEquals(left, right)) { return true; }
      if (left is null || right is null) { return false; }
      return left.Equals(right);
    }

    /// <summary>The negation of the equality operator.</summary>
    /// <param name="left">Left value.</param>
    /// <param name="right">Right value.</param>
    /// <returns>True if they differ.</returns>
		public static bool operator !=(Transform? left, Transform? right)     {
      return !(left == right);
    }

	} // class Transform

} // namespace Sbx.Core.Components
