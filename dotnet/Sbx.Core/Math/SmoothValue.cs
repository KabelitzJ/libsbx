using System;

namespace Sbx.Core.Math
{
  /// <summary>How a smoothed value approaches its target.</summary>
  public enum SmoothingMode : byte
  {
    /// <summary>At a constant speed.</summary>
    Linear,
    /// <summary>Faster the further it is from the target.</summary>
    Proportional
  } // public enum SmoothingMode

  /// <summary>
  /// A float that moves toward a target over time.
  /// Call Update every frame.
  /// </summary>
  public class SmoothValue
{
    /// <summary>The smoothed value.</summary>
    public float Current { get; private set; }
    /// <summary>The value being approached.</summary>
    public float Target  { get; private set; }

    private readonly SmoothingMode mode;

    /// <summary>Creates a smoothed value that starts at rest.</summary>
    /// <param name="value">The value.</param>
    /// <param name="mode">How it approaches the target.</param>
    public SmoothValue(float value, SmoothingMode mode)
    {
      this.mode = mode;
      Current = value;
      Target = value;
    }

    /// <summary>
    /// Adds to the target.
    /// It changes and returns the same object.
    /// </summary>
    /// <param name="value">The value.</param>
    /// <param name="v">The amount.</param>
    /// <returns>The same object.</returns>
    public static SmoothValue operator +(SmoothValue value, float v)
    {
      value.Target += v;
      return value;
    }

    /// <summary>
    /// Subtracts from the target.
    /// It changes and returns the same object.
    /// </summary>
    /// <param name="value">The value.</param>
    /// <param name="v">The amount.</param>
    /// <returns>The same object.</returns>
    public static SmoothValue operator -(SmoothValue value, float v)
    {
      value.Target -= v;
      return value;
    }

    /// <summary>
    /// Multiplies the target.
    /// It changes and returns the same object.
    /// </summary>
    /// <param name="value">The value.</param>
    /// <param name="v">The amount.</param>
    /// <returns>The same object.</returns>
    public static SmoothValue operator *(SmoothValue value, float v)
    {
      value.Target *= v;
      return value;
    }

    /// <summary>
    /// Divides the target.
    /// It changes and returns the same object.
    /// </summary>
    /// <param name="value">The value.</param>
    /// <param name="v">The amount.</param>
    /// <returns>The same object.</returns>
    public static SmoothValue operator /(SmoothValue value, float v)
    {
      value.Target /= v;
      return value;
    }

    /// <summary>A copy with the target limited to a range.</summary>
    /// <param name="value">The value.</param>
    /// <param name="min">Lower limit.</param>
    /// <param name="max">Upper limit.</param>
    /// <returns>The copy.</returns>
    public static SmoothValue Clamp(SmoothValue value, float min, float max)
    {
      return new SmoothValue(value.Current, value.mode)
      {
        Target = System.Math.Clamp(value.Target, min, max)
      };
    }

    /// <summary>The smoothed value.</summary>
    /// <returns>Current.</returns>
    public float Value()
    {
      return Current;
    }

    /// <summary>The smoothed value.</summary>
    /// <param name="value">The value.</param>
    /// <returns>Current.</returns>
    public static implicit operator float(SmoothValue value)
    {
      return value.Current;
    }

    /// <summary>Sets the target.</summary>
    /// <param name="value">New target.</param>
    public void Set(float value)
    {
      Target = value;
    }

    /// <summary>Moves toward the target.</summary>
    /// <param name="deltaTime">Seconds passed.</param>
    /// <param name="baseSpeed">Units per second, or rate per second for Proportional.</param>
    public void Update(float deltaTime, float baseSpeed)
    {
      float diff = Target - Current;

      if (MathF.Abs(diff) <= 0.000001f)
      {
        Current = Target;
        return;
      }

      float step = ComputeStep(diff, baseSpeed, deltaTime);

      if (MathF.Abs(step) >= MathF.Abs(diff))
      {
        Current = Target;
      }
      else
      {
        Current += step;
      }
    }

    private float ComputeStep(float diff, float baseSpeed, float deltaTime)
    {
      return mode switch
      {
        SmoothingMode.Linear => MathF.Sign(diff) * baseSpeed * deltaTime,
        SmoothingMode.Proportional => diff * baseSpeed * deltaTime,
        _ => 0f
      };
    }

  } // class SmoothValue

  /// <summary>A SmoothValue that moves at a constant speed.</summary>
  public class LinearSmoothValue : SmoothValue
  {

    /// <summary>Creates a smoothed value that starts at rest.</summary>
    /// <param name="value">The value.</param>
    public LinearSmoothValue(float value)
    : base(value, SmoothingMode.Linear) { }

  } // class LinearSmoothValue

  /// <summary>A SmoothValue that slows as it nears the target.</summary>
  public class ProportionalSmoothValue : SmoothValue
  {

    /// <summary>Creates a smoothed value that starts at rest.</summary>
    /// <param name="value">The value.</param>
    public ProportionalSmoothValue(float value)
    : base(value, SmoothingMode.Proportional) { }

  } // class ProportionalSmoothValue

} // namespace Sbx.Core.Math
