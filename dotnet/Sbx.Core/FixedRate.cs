using System;

namespace Sbx.Core
{

  /// <summary>
  /// Turns the engine's fixed step into a slower or faster tick, for example game logic that runs 20 times a second inside <see cref="Behavior.OnFixedUpdate"/>.
  /// It counts <see cref="Time.FixedDeltaTime"/> steps, so it follows <see cref="Time.TimeScale"/> and pauses with the simulation.
  /// </summary>
  public sealed class FixedRate
  {

    private const double Tolerance = 1e-6;

    private readonly double _interval;
    private double _accumulated;

    /// <summary>Creates a tick that runs at a rate.</summary>
    /// <param name="hertz">Ticks per second of game time. Must be above 0.</param>
    /// <exception cref="ArgumentOutOfRangeException">The rate is not above 0.</exception>
    public FixedRate(float hertz)
    {
      if (!(hertz > 0.0f))
      {
        throw new ArgumentOutOfRangeException(nameof(hertz), "A rate must be above 0.");
      }

      _interval = 1.0 / hertz;
    }

    /// <summary>Seconds of game time between two ticks.</summary>
    public float Interval => (float)_interval;

    /// <summary>
    /// Adds one fixed step and says how many ticks are due.
    /// Call it once per <see cref="Behavior.OnFixedUpdate"/>.
    /// </summary>
    /// <returns>0 on most steps for a rate below the fixed rate, 1 when a tick is due, and more than 1 for a rate above the fixed rate.</returns>
    public int Step()
    {
      _accumulated += Time.FixedDeltaTime;

      var due = (int)System.Math.Floor((_accumulated + Tolerance) / _interval);

      if (due > 0)
      {
        _accumulated = System.Math.Max(_accumulated - due * _interval, 0.0);
      }

      return due;
    }

    /// <summary>Forgets the time collected so far, so the next tick comes a full interval from now.</summary>
    public void Reset()
    {
      _accumulated = 0.0;
    }

  } // class FixedRate

} // namespace Sbx.Core
