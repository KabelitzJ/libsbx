using System;
using Sbx.Core.Math;

namespace Sbx.Core
{

  public static class Time
  {

    /** Game seconds since the last frame: the real frame time scaled by TimeScale, so 0 while the game is frozen. */
    public static float DeltaTime
    {
      get {
        float deltaTime;
        unsafe { InternalCalls.Time_DeltaTime(&deltaTime); }
        return deltaTime;
      }
    }

    /** Real seconds since the last frame, ignoring TimeScale: for UI, menus and anything that must keep moving during hit-stop or pause. */
    public static float UnscaledDeltaTime
    {
      get { unsafe { return InternalCalls.Time_UnscaledDeltaTime(); } }
    }

    /** Seconds per FixedUpdate step (Project Settings > Physics > Fixed Timestep). Not scaled: TimeScale changes how often FixedUpdate runs instead. */
    public static float FixedDeltaTime
    {
      get { unsafe { return InternalCalls.Time_FixedDeltaTime(); } }
    }

    /**
     * How fast game time runs relative to real time, like Unity's Time.timeScale: 1 is normal, 0.5 half speed, 0 frozen.
     * Scales DeltaTime, the FixedUpdate rate (physics, navigation, particles), animation and shader time; audio keeps playing at normal speed.
     * Clamped to [0, 100]. The editor resets it to 1 when Play mode starts and stops.
     */
    public static float TimeScale
    {
      get { unsafe { return InternalCalls.Time_GetTimeScale(); } }
      set { unsafe { InternalCalls.Time_SetTimeScale(value); } }
    }

  } // class Time

} // namespace Sbx.Core
