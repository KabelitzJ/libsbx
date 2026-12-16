using System.Runtime.InteropServices;
using Sbx.Core;
using Sbx.Managed.Interop;

namespace Sbx.Core.Components
{

  /// <summary>How a spatial source fades between MinDistance and MaxDistance.</summary>
  public enum AudioRolloff : uint
  {
    /// <summary>Natural falloff, never quite silent; constant past MaxDistance.</summary>
    Inverse = 0,
    /// <summary>Reaches silence at MaxDistance.</summary>
    Linear = 1,
  }

  /// <summary>
  /// The whole configuration of an AudioSource.
  /// Use it to change several fields in one call.
  /// </summary>
  [StructLayout(LayoutKind.Sequential)]
  public struct AudioSourceSettings
  {
    /// <summary>Loudness, 1 is the clip as authored.</summary>
    public float Volume;
    /// <summary>Playback speed and pitch, 1 is unchanged.</summary>
    public float Pitch;
    /// <summary>Distance within which a spatial source is at full volume.</summary>
    public float MinDistance;
    /// <summary>Distance at which the rolloff ends.</summary>
    public float MaxDistance;
    /// <summary>Strength of the Doppler effect.</summary>
    public float DopplerLevel;
    /// <summary>0 is most important; when too many sounds play at once, the highest values go silent first.</summary>
    public uint Priority;
    /// <summary>How the source fades with distance.</summary>
    public AudioRolloff Rolloff;
    private uint _loop;
    private uint _playOnAwake;
    private uint _spatial;

    /// <summary>Whether the clip repeats.</summary>
    public bool Loop
    {
      get => _loop != 0;
      set => _loop = value ? 1u : 0u;
    }

    /// <summary>Whether the source starts playing on its own when the game starts.</summary>
    public bool PlayOnAwake
    {
      get => _playOnAwake != 0;
      set => _playOnAwake = value ? 1u : 0u;
    }

    /// <summary>Positioned in 3D at the node, otherwise heard evenly at the listener (music, UI).</summary>
    public bool Spatial
    {
      get => _spatial != 0;
      set => _spatial = value ? 1u : 0u;
    }

  } // struct AudioSourceSettings

  /// <summary>Plays an audio clip from a node.</summary>
  public class AudioSource : Component
  {

    /// <summary>The whole authored configuration, as a copy: read, change, assign back.</summary>
    public AudioSourceSettings Settings
    {
      get
      {
        AudioSourceSettings value;
        unsafe { InternalCalls.AudioSource_GetSettings(UUID, &value); }
        return value;
      }
      set
      {
        unsafe { InternalCalls.AudioSource_SetSettings(UUID, &value); }
      }
    }

    /// <summary>The clip the source plays, or null.</summary>
    public AudioClip? Clip
    {
      get
      {
        ulong uuid;
        unsafe { uuid = InternalCalls.AudioSource_GetClip(UUID); }
        return AudioClip.FromHandle(uuid) as AudioClip;
      }
      set
      {
        unsafe { InternalCalls.AudioSource_SetClip(UUID, value?.UUID ?? 0); }
      }
    }

    /// <summary>
    /// The mixer group this source plays through, by name (Project Settings &gt; Audio).
    /// Setting an unknown name logs an error and keeps the current group.
    /// </summary>
    public string OutputGroup
    {
      get
      {
        var outputGroupUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!outputGroupUtf8.Fits(InternalCalls.AudioSource_GetOutputGroup(UUID, outputGroupUtf8.Buffer))) { } }
        return outputGroupUtf8.ToString();
      }
      set
      {
        var nameUtf8 = new Utf8Arg(value, stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.AudioSource_SetOutputGroup(UUID, nameUtf8.View); }
      }
    }

    /// <summary>Loudness, 1 is the clip as authored.</summary>
    public float Volume
    {
      get => Settings.Volume;
      set { var settings = Settings; settings.Volume = value; Settings = settings; }
    }

    /// <summary>Playback speed and pitch, 1 is unchanged.</summary>
    public float Pitch
    {
      get => Settings.Pitch;
      set { var settings = Settings; settings.Pitch = value; Settings = settings; }
    }

    /// <summary>Whether the clip repeats.</summary>
    public bool Loop
    {
      get => Settings.Loop;
      set { var settings = Settings; settings.Loop = value; Settings = settings; }
    }

    /// <summary>Positioned in 3D at the node, otherwise heard evenly at the listener (music, UI).</summary>
    public bool Spatial
    {
      get => Settings.Spatial;
      set { var settings = Settings; settings.Spatial = value; Settings = settings; }
    }

    /// <summary>Distance within which a spatial source is at full volume.</summary>
    public float MinDistance
    {
      get => Settings.MinDistance;
      set { var settings = Settings; settings.MinDistance = value; Settings = settings; }
    }

    /// <summary>Distance at which the rolloff ends.</summary>
    public float MaxDistance
    {
      get => Settings.MaxDistance;
      set { var settings = Settings; settings.MaxDistance = value; Settings = settings; }
    }

    /// <summary>Starts the clip from the beginning, restarting it if already playing.</summary>
    public void Play()
    {
      unsafe { InternalCalls.AudioSource_Play(UUID); }
    }

    /// <summary>Pauses playback.</summary>
    public void Pause()
    {
      unsafe { InternalCalls.AudioSource_Pause(UUID); }
    }

    /// <summary>Resumes after Pause, where it left off.</summary>
    public void UnPause()
    {
      unsafe { InternalCalls.AudioSource_UnPause(UUID); }
    }

    /// <summary>Stops playback.</summary>
    public void Stop()
    {
      unsafe { InternalCalls.AudioSource_Stop(UUID); }
    }

    /// <summary>
    /// Plays clip once on top of whatever this source is playing, from its position and output group.
    /// Clip and Volume of the source stay as they are.
    /// </summary>
    /// <param name="clip">The clip.</param>
    /// <param name="volumeScale">Multiplies the source's volume.</param>
    public void PlayOneShot(AudioClip clip, float volumeScale = 1.0f)
    {
      unsafe { InternalCalls.AudioSource_PlayOneShot(UUID, clip.UUID, volumeScale); }
    }

    /// <summary>Whether the source is playing.</summary>
    public bool IsPlaying
    {
      get { unsafe { return InternalCalls.AudioSource_GetIsPlaying(UUID); } }
    }

    /// <summary>
    /// Playback position in seconds.
    /// Setting it jumps there.
    /// </summary>
    public float Time
    {
      get { unsafe { return InternalCalls.AudioSource_GetTime(UUID); } }
      set { unsafe { InternalCalls.AudioSource_SetTime(UUID, value); } }
    }

  } // class AudioSource

} // namespace Sbx.Core.Components
