using System;
using Sbx.Core.Math;

namespace Sbx.Core
{

  /// <summary>Frame and fixed step timing, and the game's time scale.</summary>
  public static class Time
  {

    /// <summary>
    /// Game seconds since the last frame: the real frame time scaled by TimeScale, so 0 while the game is frozen.
    /// In OnFixedUpdate use FixedDeltaTime instead.
    /// </summary>
    public static float DeltaTime
    {
      get {
        float deltaTime;
        unsafe { InternalCalls.Time_DeltaTime(&deltaTime); }
        return deltaTime;
      }
    }

    /// <summary>Real seconds since the last frame, ignoring TimeScale. For UI, menus and anything that must keep moving during hit-stop or pause.</summary>
    public static float UnscaledDeltaTime
    {
      get { unsafe { return InternalCalls.Time_UnscaledDeltaTime(); } }
    }

    /// <summary>
    /// Seconds per FixedUpdate step (Project Settings, Physics, Fixed Timestep).
    /// Not scaled: TimeScale changes how often FixedUpdate runs instead.
    /// </summary>
    public static float FixedDeltaTime
    {
      get { unsafe { return InternalCalls.Time_FixedDeltaTime(); } }
    }

    /// <summary>
    /// How fast game time runs relative to real time: 1 is normal, 0.5 half speed, 0 frozen. Clamped to 0 to 100.
    /// Scales DeltaTime, the FixedUpdate rate (physics, navigation, particles), animation and shader time. Audio keeps playing at normal speed.
    /// The editor resets it to 1 when Play mode starts and stops.
    /// </summary>
    public static float TimeScale
    {
      get { unsafe { return InternalCalls.Time_GetTimeScale(); } }
      set { unsafe { InternalCalls.Time_SetTimeScale(value); } }
    }

  } // class Time

} // namespace Sbx.Core
