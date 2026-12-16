using System.Runtime.InteropServices;

namespace Sbx.Core.Math
{
  /// <summary>A 2D vector.</summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct Vector2
  {

    /// <summary>(0, 0).</summary>
    public static Vector2 Zero = new Vector2(0, 0);
    /// <summary>(1, 1).</summary>
    public static Vector2 One = new Vector2(1, 1);
    /// <summary>(1, 0).</summary>
    public static Vector2 Right = new Vector2(1, 0);
    /// <summary>(-1, 0).</summary>
    public static Vector2 Left = new Vector2(-1, 0);
    /// <summary>(0, 1).</summary>
    public static Vector2 Up = new Vector2(0, 1);
    /// <summary>(0, -1).</summary>
    public static Vector2 Down = new Vector2(0, -1);

    /// <summary>X component.</summary>
    public float X;
    /// <summary>Y component.</summary>
    public float Y;

    /// <summary>Creates a vector.</summary>
    /// <param name="x">X component.</param>
    /// <param name="y">Y component.</param>
    public Vector2(float x, float y)
    {
      X = x;
      Y = y;
    }

    /// <summary>Creates a vector with equal components, or takes X and Y of a Vector3.</summary>
    /// <param name="scalar">Value for every component.</param>
    public Vector2(float scalar)
    : this(scalar, scalar)
    { }

    /// <summary>Creates a vector with equal components, or takes X and Y of a Vector3.</summary>
    /// <param name="vector">The vector.</param>
    public Vector2(Vector3 vector)
    : this(vector.X, vector.Y) 
    { }

    /// <summary>Squared length, cheaper than Length.</summary>
    /// <returns>The squared length.</returns>
    public float LengthSquared()
    {
      return X * X + Y * Y;
    }

    /// <summary>Length of the vector.</summary>
    /// <returns>The length.</returns>
    public float Length()
    {
      return MathF.Sqrt(LengthSquared());
    }

    /// <summary>
    /// A unit length copy.
    /// A zero vector stays zero.
    /// </summary>
    /// <returns>The copy.</returns>
    public Vector2 Normalized()
    {
      float lenSq = LengthSquared();

      if (lenSq < 1e-6f)
      {
        return new Vector2(X, Y);
      }

      float invLen = 1.0f / MathF.Sqrt(lenSq);

      return new Vector2(X * invLen, Y * invLen);
    }

    /// <summary>Distance between two points.</summary>
    /// <param name="other">The other vector.</param>
    /// <returns>The distance.</returns>
    public float Distance(Vector2 other)
    {
      return MathF.Sqrt(MathF.Pow(other.X - X, 2) + MathF.Pow(other.Y - Y, 2));
    }

    /// <summary>Distance between two points.</summary>
    /// <param name="p1">First point.</param>
    /// <param name="p2">Second point.</param>
    /// <returns>The distance.</returns>
    public static float Distance(Vector2 p1, Vector2 p2)
    {
      return MathF.Sqrt(MathF.Pow(p2.X - p1.X, 2) + MathF.Pow(p2.Y - p1.Y, 2));
    }

    /// <summary>Blends from p1 to p2.</summary>
    /// <param name="p1">First point.</param>
    /// <param name="p2">Second point.</param>
    /// <param name="maxDistanceDelta">Blend factor, clamped to 0 to 1.</param>
    /// <returns>The blend.</returns>
    public static Vector2 Lerp(Vector2 p1, Vector2 p2, float maxDistanceDelta)
    {
      if (maxDistanceDelta < 0.0f)
      {
        return p1;
      }

      if (maxDistanceDelta > 1.0f)
      {
        return p2;
      }

      return p1 + ((p2 - p1) * maxDistanceDelta);
    }

    /// <summary>Dot product.</summary>
    /// <param name="lhs">Left operand.</param>
    /// <param name="rhs">Right operand.</param>
    /// <returns>The dot product.</returns>
    public static float Dot(Vector2 lhs, Vector2 rhs) {
      return lhs.X * rhs.X + lhs.Y * rhs.Y; 
    }

    /// <summary>Component wise minimum.</summary>
    /// <param name="lhs">Left operand.</param>
    /// <param name="rhs">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 Min(Vector2 lhs, Vector2 rhs)
    {
      return new Vector2(MathF.Min(lhs.X, rhs.X), MathF.Min(lhs.Y, rhs.Y));
    }

    /// <summary>Component wise maximum.</summary>
    /// <param name="lhs">Left operand.</param>
    /// <param name="rhs">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 Max(Vector2 lhs, Vector2 rhs)
    {
      return new Vector2(MathF.Max(lhs.X, rhs.X), MathF.Max(lhs.Y, rhs.Y));
    }

    /// <summary>Component wise or scalar multiplication.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="scalar">Value for every component.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator *(Vector2 left, float scalar)
    {
      return new Vector2(left.X * scalar, left.Y * scalar);
    }

    /// <summary>Component wise or scalar multiplication.</summary>
    /// <param name="scalar">Value for every component.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator *(float scalar, Vector2 right) 
    {
      return  new Vector2(scalar * right.X, scalar * right.Y);
    }
    
    /// <summary>Component wise or scalar multiplication.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator *(Vector2 left, Vector2 right) 
    {
      return  new Vector2(left.X * right.X, left.Y * right.Y);
    }
    
    /// <summary>Component wise or scalar division.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator /(Vector2 left, Vector2 right) 
    {
      return  new Vector2(left.X / right.X, left.Y / right.Y);
    }
    
    /// <summary>Component wise or scalar division.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="scalar">Value for every component.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator /(Vector2 left, float scalar) 
    {
      return  new Vector2(left.X / scalar, left.Y / scalar);
    }
    
    /// <summary>Component wise or scalar division.</summary>
    /// <param name="scalar">Value for every component.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator /(float scalar, Vector2 right) 
    {
      return  new Vector2(scalar / right.X, scalar / right.Y);
    }
    
    /// <summary>Addition.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator +(Vector2 left, Vector2 right) 
    {
      return  new Vector2(left.X + right.X, left.Y + right.Y);
    }
    
    /// <summary>Addition.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator +(Vector2 left, float right) 
    {
      return  new Vector2(left.X + right, left.Y + right);
    }
    
    /// <summary>Subtraction or negation.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator -(Vector2 left, Vector2 right) 
    {
      return  new Vector2(left.X - right.X, left.Y - right.Y);
    }
    
    /// <summary>Subtraction or negation.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator -(Vector2 left, float right) 
    {
      return  new Vector2(left.X - right, left.Y - right);
    }

    /// <summary>Subtraction or negation.</summary>
    /// <param name="vector">The vector.</param>
    /// <returns>The result.</returns>
    public static Vector2 operator -(Vector2 vector)
    {
      return new Vector2(-vector.X, -vector.Y);
    }
    
    /// <inheritdoc/>
    public override bool Equals(object obj) 
    {
      return  obj is Vector2 other && Equals(other);
    }
    
    /// <inheritdoc/>
    public bool Equals(Vector2 right) 
    {
      return  X == right.X && Y == right.Y;
    }
    
    /// <inheritdoc/>
    public override int GetHashCode() 
    {
      return  (X, Y).GetHashCode();
    }
    
    /// <summary>Component wise equality.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>True if equal.</returns>
    public static bool operator ==(Vector2 left, Vector2 right) 
    {
      return  left.Equals(right);
    }
    
    /// <summary>Component wise inequality.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>True if different.</returns>
    public static bool operator !=(Vector2 left, Vector2 right) 
    {
      return  !(left == right);
    }

    /// <summary>The components as text.</summary>
    /// <returns>The text.</returns>
    public override string ToString()
    {
      return string.Format("Vector2[{0}, {1}]", X, Y);
    }
    
  } // struct Vector2
  
} // namespace Sbx.Core.Math
