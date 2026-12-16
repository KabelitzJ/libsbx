using System;
using System.Runtime.InteropServices;

namespace Sbx.Core.Math
{
  /// <summary>A rotation as a unit quaternion.</summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct Quaternion : IEquatable<Quaternion>
  {

    /// <summary>No rotation.</summary>
    public static readonly Quaternion Identity = new Quaternion(0, 0, 0, 1);

    /// <summary>X component.</summary>
    public float X;
    /// <summary>Y component.</summary>
    public float Y;
    /// <summary>Z component.</summary>
    public float Z;
    /// <summary>Scalar component.</summary>
    public float W;

    /// <summary>The vector part.</summary>
    public Vector3 XYZ
    {
      get => new Vector3(X, Y, Z);
      set
      {
        X = value.X;
        Y = value.Y;
        Z = value.Z;
      }
    }
    
    /// <summary>The opposite rotation for a unit quaternion.</summary>
    public Quaternion Conjugate
    {
      get => new Quaternion(-X, -Y, -Z, W);
    }

    /// <summary>Creates a quaternion from components.</summary>
    /// <param name="x">X component.</param>
    /// <param name="y">Y component.</param>
    /// <param name="z">Z component.</param>
    /// <param name="w">W component.</param>
    public Quaternion(float x, float y, float z, float w)
    {
      X = x;
      Y = y;
      Z = z;
      W = w;
    }

    /// <summary>Creates a quaternion from a vector part and a scalar part.</summary>
    /// <param name="xyz">Vector part.</param>
    /// <param name="w">Scalar part.</param>
    public Quaternion(Vector3 xyz, float w)
    {
      X = xyz.X;
      Y = xyz.Y;
      Z = xyz.Z;
      W = w;
    }

    /// <summary>
    /// Creates a rotation from Euler angles in radians.
    /// Note that FromEulerAngles takes degrees.
    /// </summary>
    /// <param name="euler">Radians per axis.</param>
    public Quaternion(Vector3 euler)
    {
      Vector3 cos = Vector3.Cos(euler * 0.5f);
      Vector3 sin = Vector3.Sin(euler * 0.5f);

      X = sin.X * cos.Y * cos.Z - cos.X * sin.Y * sin.Z;
      Y = cos.X * sin.Y * cos.Z + sin.X * cos.Y * sin.Z;
      Z = cos.X * cos.Y * sin.Z - sin.X * sin.Y * cos.Z;
      W = cos.X * cos.Y * cos.Z + sin.X * sin.Y * sin.Z;
    }

    /// <summary>Rotates a vector, or combines two rotations so that b applies first.</summary>
    /// <param name="q">The rotation.</param>
    /// <param name="v">The amount.</param>
    /// <returns>The result.</returns>
		public static Vector3 operator*(Quaternion q, Vector3 v)
		{
			Vector3 qv = new Vector3(q.X, q.Y, q.Z);
			Vector3 uv = Vector3.Cross(qv, v);
      Vector3 uuv = Vector3.Cross(qv, uv);

			return v + ((uv * q.W) + uuv) * 2.0f;
		}

    /// <summary>Rotates a vector, or combines two rotations so that b applies first.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <returns>The result.</returns>
		public static Quaternion operator*(Quaternion a, Quaternion b)
		{
			Quaternion result = new Quaternion();

			result.X = a.W * b.X + a.X * b.W + a.Y * b.Z - a.Z * b.Y;
			result.Y = a.W * b.Y + a.Y * b.W + a.Z * b.X - a.X * b.Z;
			result.Z = a.W * b.Z + a.Z * b.W + a.X * b.Y - a.Y * b.X;
			result.W = a.W * b.W - a.X * b.X - a.Y * b.Y - a.Z * b.Z;

			return result;
		}

    /// <summary>Dot product of two quaternions.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <returns>The dot product.</returns>
    public static float Dot(Quaternion a, Quaternion b)
    {
      return a.X * b.X + a.Y * b.Y + a.Z * b.Z + a.W * b.W;
    }

    /// <summary>Normalized linear blend.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <param name="t">Blend factor, 0 to 1.</param>
    /// <returns>The blend.</returns>
    public static Quaternion Lerp(Quaternion a, Quaternion b, float t)
    {
      t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);

      // Shortest path
      float dot = Dot(a, b);

      if (dot < 0.0f)
      {
        b.X = -b.X;
        b.Y = -b.Y;
        b.Z = -b.Z;
        b.W = -b.W;
      }

      Quaternion result = new Quaternion(
        a.X + (b.X - a.X) * t,
        a.Y + (b.Y - a.Y) * t,
        a.Z + (b.Z - a.Z) * t,
        a.W + (b.W - a.W) * t
      );

      result.Normalize();

      return result;
    }

    /// <summary>Spherical blend at constant angular speed.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <param name="t">Blend factor, 0 to 1.</param>
    /// <returns>The blend.</returns>
    public static Quaternion Slerp(Quaternion a, Quaternion b, float t)
    {
      t = System.Math.Clamp(t, 0.0f, 1.0f);

      float dot = Dot(a, b);

      if (dot < 0.0f)
      {
        b.X = -b.X;
        b.Y = -b.Y;
        b.Z = -b.Z;
        b.W = -b.W;
        dot = -dot;
      }

      // If very close, fallback to lerp
      if (dot > 0.9995f)
      {
        return Lerp(a, b, t);
      }

      float theta0 = MathF.Acos(dot);
      float theta = theta0 * t;

      float sinTheta = MathF.Sin(theta);
      float sinTheta0 = MathF.Sin(theta0);

      float s0 = MathF.Cos(theta) - dot * sinTheta / sinTheta0;
      float s1 = sinTheta / sinTheta0;

      return new Quaternion(
        (a.X * s0) + (b.X * s1),
        (a.Y * s0) + (b.Y * s1),
        (a.Z * s0) + (b.Z * s1),
        (a.W * s0) + (b.W * s1)
      );
    }

    /// <summary>Creates a rotation from Euler angles in degrees.</summary>
    /// <param name="euler">Pitch, yaw and roll in degrees.</param>
    /// <returns>The rotation.</returns>
    public static Quaternion FromEulerAngles(Vector3 euler)
    {
      return FromEulerAngles(euler.X, euler.Y, euler.Z);
    }

    /// <summary>Creates a rotation from pitch, yaw and roll in degrees.</summary>
    /// <param name="pitch">Rotation about X in degrees.</param>
    /// <param name="yaw">Rotation about Y in degrees.</param>
    /// <param name="roll">Rotation about Z in degrees.</param>
    /// <returns>The rotation.</returns>
    public static Quaternion FromEulerAngles(float pitch, float yaw, float roll)
    {
      float p = Angle.ToRadians(pitch * 0.5f);
      float y = Angle.ToRadians(yaw * 0.5f);
      float r = Angle.ToRadians(roll * 0.5f);

      float sinp = MathF.Sin(p);
      float cosp = MathF.Cos(p);
      float siny = MathF.Sin(y);
      float cosy = MathF.Cos(y);
      float sinr = MathF.Sin(r);
      float cosr = MathF.Cos(r);

      return new Quaternion(
        cosy * sinp * cosr + siny * cosp * sinr,
        siny * cosp * cosr - cosy * sinp * sinr,
        cosy * cosp * sinr - siny * sinp * cosr,
        cosy * cosp * cosr + siny * sinp * sinr
      );
    }

    /// <summary>The rotation as Euler angles in degrees.</summary>
    /// <returns>Pitch, yaw and roll.</returns>
    public Vector3 EulerAngles()
    {
      Vector3 angles;

      float sinp = 2.0f * (W * X - Y * Z);

      if (MathF.Abs(sinp) >= 1.0f)
      {
        angles.X = MathF.CopySign(90.0f, sinp);
      } 
      else
      {
        angles.X = Angle.ToDegrees(MathF.Asin(sinp));
      }

      float siny = 2.0f * (W * Y + Z * X);
      float cosy = 1.0f - 2.0f * (X * X + Y * Y);
      angles.Y = Angle.ToDegrees(MathF.Atan2(siny, cosy));

      float sinr = 2.0f * (W * Z + X * Y);
      float cosr = 1.0f - 2.0f * (Z * Z + X * X);
      angles.Z = Angle.ToDegrees(MathF.Atan2(sinr, cosr));

      return angles;
    }

    /// <summary>A rotation about an axis.</summary>
    /// <param name="axis">The rotation axis.</param>
    /// <param name="angle">The angle in radians.</param>
    /// <returns>The rotation.</returns>
    public static Quaternion FromAxisAngle(Vector3 axis, float angle)
    {
      axis = axis.Normalized();

      float half = angle * 0.5f;
      float sin = MathF.Sin(half);

      return new Quaternion(
        axis.X * sin,
        axis.Y * sin,
        axis.Z * sin,
        MathF.Cos(half)
      );
    }

    /// <summary>Scales the quaternion to unit length.</summary>
    public void Normalize()
    {
      float mag = MathF.Sqrt(X * X + Y * Y + Z * Z + W * W);

      if (mag > 0.0f)
      {
        X /= mag;
        Y /= mag;
        Z /= mag;
        W /= mag;
      }
    }

    /// <inheritdoc/>
    public override int GetHashCode()
    {
      return (W, X, Y, Z).GetHashCode();
    }

    /// <inheritdoc/>
		public override bool Equals(object obj) 
    {
      return obj is Quaternion other && Equals(other);
    }

    /// <inheritdoc/>
		public bool Equals(Quaternion right) 
    {
      return X == right.X && Y == right.Y && Z == right.Z && W == right.W;
    }

    /// <summary>Component wise equality.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>True if equal.</returns>
		public static bool operator==(Quaternion left, Quaternion right) 
    {
      return left.Equals(right);
    }
    
    /// <summary>Component wise inequality.</summary>
    /// <param name="left">Left operand.</param>
    /// <param name="right">Right operand.</param>
    /// <returns>True if different.</returns>
		public static bool operator!=(Quaternion left, Quaternion right) 
    {
      return !(left == right);
    }
    
  } // struct Quaternion

} // namespace Sbx.Core.Math