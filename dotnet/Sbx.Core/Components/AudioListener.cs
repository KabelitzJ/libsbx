using Sbx.Core;

namespace Sbx.Core.Components
{

  /// <summary>
  /// Where the scene is heard from.
  /// Without one, the active camera listens.
  /// </summary>
  public class AudioListener : Component
  {

    /// <summary>Scales everything this listener hears.</summary>
    public float Volume
    {
      get { unsafe { return InternalCalls.AudioListener_GetVolume(UUID); } }
      set { unsafe { InternalCalls.AudioListener_SetVolume(UUID, value); } }
    }

  } // class AudioListener

} // namespace Sbx.Core.Components
