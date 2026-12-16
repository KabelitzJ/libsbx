using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>
  /// Scene-wide audio: fire-and-forget sounds and mixer group volumes.
  /// Mixer groups are set up under Project Settings &gt; Audio.
  /// </summary>
  public static class Audio
  {

    /// <summary>
    /// Plays clip once at position (3D), routed to Master.
    /// Pauses with the simulation like any scene audio.
    /// </summary>
    /// <param name="clip">The clip.</param>
    /// <param name="position">Where to play it.</param>
    /// <param name="volume">Loudness, 1 is unchanged.</param>
    public static void PlayClipAtPoint(AudioClip clip, Vector3 position, float volume = 1.0f)
    {
      unsafe { InternalCalls.Audio_PlayClipAtPoint(clip.UUID, &position, volume); }
    }

    /// <summary>
    /// Overrides a mixer group's volume for this session, e.g. from a settings menu slider.
    /// The project's own value is untouched.
    /// Returns false if no group has that name.
    /// </summary>
    /// <param name="group">Mixer group name.</param>
    /// <param name="volume">Loudness, 1 is unchanged.</param>
    /// <returns>False if no group has that name.</returns>
    public static bool SetMixerGroupVolume(string group, float volume)
    {
      var nameUtf8 = new Utf8Arg(group, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Audio_SetMixerGroupVolume(nameUtf8.View, volume); }
    }

    /// <summary>The group's own volume, including any SetMixerGroupVolume override; 1 for an unknown group.</summary>
    /// <param name="group">Mixer group name.</param>
    /// <returns>The volume.</returns>
    public static float GetMixerGroupVolume(string group)
    {
      var nameUtf8 = new Utf8Arg(group, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Audio_GetMixerGroupVolume(nameUtf8.View); }
    }

    /// <summary>Drops a SetMixerGroupVolume override, returning to the project's volume.</summary>
    /// <param name="group">Mixer group name.</param>
    public static void ResetMixerGroupVolume(string group)
    {
      var nameUtf8 = new Utf8Arg(group, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Audio_ResetMixerGroupVolume(nameUtf8.View); }
    }

  } // class Audio

} // namespace Sbx.Core
