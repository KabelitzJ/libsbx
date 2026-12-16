using System.Runtime.InteropServices;

namespace Sbx.Core.Math
{

  /// <summary>
  /// A 3D vector.
  /// Y is up and -Z is forward.
  /// </summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct Vector3 : IEquatable<Vector3>
  {

    /// <summary>(0, 0, 0).</summary>
    public static Vector3 Zero = new Vector3(0, 0, 0);
    /// <summary>(1, 1, 1).</summary>
    public static Vector3 One = new Vector3(1, 1, 1);
    /// <summary>(0, 0, -1).</summary>
    public static Vector3 Forward = new Vector3(0, 0, -1);
    /// <summary>(0, 0, 1).</summary>
    public static Vector3 Back = new Vector3(0, 0, 1);
    /// <summary>(1, 0, 0).</summary>
    public static Vector3 Right = new Vector3(1, 0, 0);
    /// <summary>(-1, 0, 0).</summary>
    public static Vector3 Left = new Vector3(-1, 0, 0);
    /// <summary>(0, 1, 0).</summary>
    public static Vector3 Up = new Vector3(0, 1, 0);
    /// <summary>(0, -1, 0).</summary>
    public static Vector3 Down = new Vector3(0, -1, 0);

    /// <summary>Positive infinity in every component.</summary>
    public static Vector3 Inifinity = new Vector3(float.PositiveInfinity);

    /// <summary>X component.</summary>
    public float X;
    /// <summary>Y component.</summary>
    public float Y;
    /// <summary>Z component.</summary>
    public float Z;

    /// <summary>Creates a vector.</summary>
    /// <param name="x">X component.</param>
    /// <param name="y">Y component.</param>
    /// <param name="z">Z component.</param>
    public Vector3(float x, float y, float z)
    {
      X = x;
      Y = y;
      Z = z;
    }

    /// <summary>Creates a vector with equal components.</summary>
    /// <param name="scalar">Value for every component.</param>
    public Vector3(float scalar)
    : this(scalar, scalar, scalar)
    { }

    /// <summary>Creates a vector from a Vector2 and one more component.</summary>
    /// <param name="x">X component.</param>
    /// <param name="yz">Y and Z.</param>
    public Vector3(float x, Vector2 yz)
    : this(x, yz.X, yz.Y)
    { }

    /// <summary>Creates a vector from a Vector2 and one more component.</summary>
    /// <param name="xy">X and Y.</param>
    /// <param name="z">Z component.</param>
    public Vector3(Vector2 xy, float z = 0.0f)
    : this(xy.X, xy.Y, z)
    { }

    /// <summary>Component wise or scalar multiplication.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="scalar">Value for every component.</param>
    /// <returns>The result.</returns>
    public static Vector3 operator*(Vector3 left, float scalar)
    {
      return new Vector3(left.X * scalar, left.Y * scalar, left.Z * scalar);
    }

    /// <summary>Component wise or scalar multiplication.</summary>
    /// <param name="scalar">Value for every component.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector3 operator*(float scalar, Vector3 right)
    {
      return new Vector3(scalar * right.X, scalar * right.Y, scalar * right.Z);
    }

    /// <summary>Component wise or scalar multiplication.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
    public static Vector3 operator*(Vector3 left, Vector3 right)
    {
      return new Vector3(left.X * right.X, left.Y * right.Y, left.Z * right.Z);
    }

    /// <summary>Component wise or scalar division.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator/(Vector3 left, Vector3 right) 
    {
      return new Vector3(left.X / right.X, left.Y / right.Y, left.Z / right.Z);
    }
    
    /// <summary>Component wise or scalar division.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="scalar">Value for every component.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator/(Vector3 left, float scalar) 
    {
      return new Vector3(left.X / scalar, left.Y / scalar, left.Z / scalar);
    }
    
    /// <summary>Component wise or scalar division.</summary>
    /// <param name="scalar">Value for every component.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator/(float scalar, Vector3 right) 
    {
      return new Vector3(scalar/ right.X, scalar/ right.Y, scalar/ right.Z);
    }
    
    /// <summary>Addition.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator+(Vector3 left, Vector3 right) 
    {
      return new Vector3(left.X + right.X, left.Y + right.Y, left.Z + right.Z);
    }
    
    /// <summary>Addition.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator+(Vector3 left, float right) 
    {
      return new Vector3(left.X + right, left.Y + right, left.Z + right);
    }
    
    /// <summary>Subtraction or negation.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator-(Vector3 left, Vector3 right) 
    {
      return new Vector3(left.X - right.X, left.Y - right.Y, left.Z - right.Z);
    }
    
    /// <summary>Subtraction or negation.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator-(Vector3 left, float right) 
    {
      return new Vector3(left.X - right, left.Y - right, left.Z - right);
    }

    /// <summary>Subtraction or negation.</summary>
    /// <param name="vector">The vector.</param>
    /// <returns>The result.</returns>
    public static Vector3 operator-(Vector3 vector)
    {
      return new Vector3(-vector.X, -vector.Y, -vector.Z);
    }

    /// <inheritdoc/>
    public override bool Equals(object obj)
    {
      return obj is Vector3 other && Equals(other);
    }

    /// <inheritdoc/>
    public bool Equals(Vector3 other) {
      return X == other.X && Y == other.Y && Z == other.Z;
    }

    /// <inheritdoc/>
    public override int GetHashCode()
    {
      return (X, Y, Z).GetHashCode();
    }

    /// <summary>Component wise equality.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>True if equal.</returns>
    public static bool operator==(Vector3 left, Vector3 right)
    {
      return left.Equals(right);
    }

    /// <summary>Component wise inequality.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>True if different.</returns>
    public static bool operator!=(Vector3 left, Vector3 right)
    {
      return !(left == right);
    }

    /// <summary>Squared length, cheaper than Length.</summary>
    /// <returns>The squared length.</returns>
    public float LengthSquared()
    {
      return X * X + Y * Y + Z * Z;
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
    public Vector3 Normalized()
		{
			float length = Length();

			return length > 0.0f ? Create(this, v => v / length) : new Vector3(X, Y, Z);
		}

    /// <summary>
    /// Scales this vector to unit length.
    /// A zero vector stays zero.
    /// </summary>
		public void Normalize()
		{
			float length = Length();

			if (length > 0.0f)
      {
				Apply(v => v / length);
      }
		}

    /// <summary>Distance between two points.</summary>
    /// <param name="other">The other vector.</param>
    /// <returns>The distance.</returns>
    public float Distance(Vector3 other)
		{
			return MathF.Sqrt(MathF.Pow(other.X - X, 2) + MathF.Pow(other.Y - Y, 2) + MathF.Pow(other.Z - Z, 2));
		}

    /// <summary>Distance between two points.</summary>
    /// <param name="lhs">Left operand.</param>
    /// <param name="rhs">Right operand.</param>
    /// <returns>The distance.</returns>
		public static float Distance(Vector3 lhs, Vector3 rhs)
		{
			return MathF.Sqrt(MathF.Pow(rhs.X - lhs.X, 2) + MathF.Pow(rhs.Y - lhs.Y, 2) + MathF.Pow(rhs.Z - lhs.Z, 2));
		}

    /// <summary>Dot product.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <returns>The dot product.</returns>
    public static float Dot(Vector3 a, Vector3 b)
    {
      return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
    }

    /// <summary>Cross product.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <returns>The perpendicular vector.</returns>
    public static Vector3 Cross(Vector3 a, Vector3 b)
		{
			return new Vector3(
				a.Y * b.Z - b.Y * a.Z,
				a.Z * b.X - b.Z * a.X,
				a.X * b.Y - b.X * a.Y
			);
		}

    /// <summary>Component wise absolute value.</summary>
    /// <param name="vector">The vector.</param>
    /// <returns>The result.</returns>
    public static Vector3 Abs(Vector3 vector)
    {
      return Create(vector, MathF.Abs);
    }

    /// <summary>Limits each component to a range.</summary>
    /// <param name="vector">The vector.</param>
    /// <param name="min">Lower limit.</param>
    /// <param name="max">Upper limit.</param>
    /// <returns>The result.</returns>
    public static Vector3 Clamp(Vector3 vector, Vector3 min, Vector3 max)
    {
      return new Vector3(
        System.Math.Clamp(vector.X, min.X, max.X),
        System.Math.Clamp(vector.Y, min.Y, max.Y),
        System.Math.Clamp(vector.Z, min.Z, max.Z)
      );
    }

    /// <summary>Component wise cosine of radians.</summary>
    /// <param name="vector">The vector.</param>
    /// <returns>The result.</returns>
    public static Vector3 Cos(Vector3 vector)
    {
      return Create(vector, MathF.Cos);
    }

    /// <summary>Component wise sine of radians.</summary>
    /// <param name="vector">The vector.</param>
    /// <returns>The result.</returns>
    public static Vector3 Sin(Vector3 vector)
    {
      return Create(vector, MathF.Sin);
    }

    /// <summary>Blends two vectors. t is clamped.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <param name="t">Blend factor, 0 to 1.</param>
    /// <returns>The blend.</returns>
    public static Vector3 Lerp(Vector3 a, Vector3 b, float t)
    {
      t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);

      return a + (b - a) * t;
    }

    /// <summary>The components as text.</summary>
    /// <returns>The text.</returns>
    public override string ToString()
    {
      return string.Format("Vector3[{0}, {1}, {2}]", X, Y, Z);
    }

    /// <summary>Replaces each component with the function's result.</summary>
    /// <param name="function">Applied to each component.</param>
    public void Apply(Func<float, float> function)
		{
			X = function(X);
			Y = function(Y);
			Z = function(Z);
		}

    /// <summary>A new vector from applying a function to each component.</summary>
    /// <param name="vector">The vector.</param>
    /// <param name="function">Applied to each component.</param>
    /// <returns>The vector.</returns>
    public static Vector3 Create(Vector3 vector, Func<float, float> function)
    {
      return new Vector3(function(vector.X), function(vector.Y), function(vector.Z));
    }

  } // struct Vector3

} // namespace Sbx.Core.Math
