using Sbx.Core;
using Sbx.Managed.Interop;

namespace Sbx.Core.Components
{

  /// <summary>Plays a particle effect asset at a node.</summary>
  public class ParticleEffect : Component
  {

    /// <summary>Assigns which particle effect this component plays.</summary>
    /// <param name="path">Project relative path, e.g. "particles/spark.particle_effect".</param>
    public void Load(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.ParticleEffect_Load(UUID, pathUtf8.View); }
    }

    /// <summary>Starts or resumes the effect.</summary>
    public void Play()
    {
      unsafe { InternalCalls.ParticleEffect_Play(UUID); }
    }

    /// <summary>Pauses the effect.</summary>
    public void Pause()
    {
      unsafe { InternalCalls.ParticleEffect_Pause(UUID); }
    }

    /// <summary>Stops the effect.</summary>
    public void Stop()
    {
      unsafe { InternalCalls.ParticleEffect_Stop(UUID); }
    }

    /// <summary>Whether the effect repeats.</summary>
    public bool Loop
    {
      get { unsafe { return InternalCalls.ParticleEffect_GetLoop(UUID); } }
      set { unsafe { InternalCalls.ParticleEffect_SetLoop(UUID, value); } }
    }

    /// <summary>Whether the effect is playing.</summary>
    public bool IsPlaying
    {
      get { unsafe { return InternalCalls.ParticleEffect_GetIsPlaying(UUID); } }
    }

  } // class ParticleEffect

} // namespace Sbx.Core.Components
