using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>
  /// A WAV/MP3/FLAC/OGG asset as the engine cooks it.
  /// A shared, cached asset like Font; nothing to dispose.
  /// Usable as a script field: assign it in the Inspector like a Texture2D.
  /// </summary>
  public sealed class AudioClip : Managed.INativeHandle
  {
    private readonly ulong _uuid;

    /// <summary>The asset's id.</summary>
    public ulong UUID => _uuid;

    ulong Managed.INativeHandle.Handle => _uuid;

    internal AudioClip(ulong uuid)
    {
      _uuid = uuid;
    }

    /// <summary>Used by the engine to restore a reference from a stored id.</summary>
    /// <param name="handle">The id.</param>
    /// <returns>The clip, or null for 0.</returns>
    public static object? FromHandle(ulong handle) => handle != 0 ? new AudioClip(handle) : null;

    /// <summary>Loads a clip.</summary>
    /// <param name="path">e.g. "audio/explosion.wav".</param>
    /// <returns>The clip, or null if it cannot be loaded.</returns>
    public static AudioClip? Load(string path)
    {
      ulong uuid;
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.AudioClip_Load(pathUtf8.View); }
      return uuid != 0 ? new AudioClip(uuid) : null;
    }

    /// <summary>
    /// False for a while after Load: the clip decodes on a background thread.
    /// Playing it before then simply starts once it's ready.
    /// </summary>
    public bool IsLoaded
    {
      get { unsafe { return InternalCalls.AudioClip_IsLoaded(_uuid); } }
    }

    /// <summary>Seconds; 0 until loaded.</summary>
    public float Length
    {
      get { unsafe { return InternalCalls.AudioClip_GetLength(_uuid); } }
    }

    /// <summary>1 or 2 after import; 0 until loaded.</summary>
    public int Channels
    {
      get { unsafe { return (int)InternalCalls.AudioClip_GetChannels(_uuid); } }
    }

    /// <summary>Sample rate in Hz; 0 until loaded.</summary>
    public int Frequency
    {
      get { unsafe { return (int)InternalCalls.AudioClip_GetFrequency(_uuid); } }
    }

  } // class AudioClip

} // namespace Sbx.Core
