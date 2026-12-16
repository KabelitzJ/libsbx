namespace Sbx.Core
{

  /// <summary>Rendering options for the whole game.</summary>
  public static class RenderSettings
  {

    /// <summary>
    /// Draws opaque geometry as wireframe instead of filled triangles.
    /// Off by default.
    /// </summary>
    public static bool WireframeEnabled
    {
      get { unsafe { return InternalCalls.RenderSettings_GetWireframeEnabled(); } }
      set { unsafe { InternalCalls.RenderSettings_SetWireframeEnabled(value); } }
    }

    /// <summary>
    /// MSAA samples per pixel: 1 (off), 2, 4 or 8.
    /// Clamped to what the GPU supports.
    /// Changing it rebuilds the renderer's targets and pipelines next frame, so expect a hitch: a settings menu thing, not a per-frame one.
    /// Changes the open project's value, like Project Settings &gt; Rendering.
    /// </summary>
    public static uint MsaaSamples
    {
      get { unsafe { return InternalCalls.RenderSettings_GetMsaaSamples(); } }
      set { unsafe { InternalCalls.RenderSettings_SetMsaaSamples(value); } }
    }

    /// <summary>
    /// How much on-screen error a mesh's simplified detail levels may show before the renderer uses them: above 1 keeps detail longer, below 1 switches to coarser levels sooner.
    /// Changes the open project's value, like Project Settings &gt; Rendering.
    /// </summary>
    public static float LodBias
    {
      get { unsafe { return InternalCalls.RenderSettings_GetLodBias(); } }
      set { unsafe { InternalCalls.RenderSettings_SetLodBias(value); } }
    }

    /// <summary>
    /// Whether the camera skips meshes hidden behind what it drew last frame.
    /// Changes the open project's value, like Project Settings &gt; Rendering.
    /// </summary>
    public static bool OcclusionCulling
    {
      get { unsafe { return InternalCalls.RenderSettings_GetOcclusionCulling(); } }
      set { unsafe { InternalCalls.RenderSettings_SetOcclusionCulling(value); } }
    }

    /// <summary>
    /// Volumetric fog froxels across the screen, 16 to 256; more is sharper and costs more.
    /// Changes the open project's value, like Project Settings &gt; Rendering.
    /// </summary>
    public static uint VolumetricFogVolumeSize
    {
      get { unsafe { return InternalCalls.RenderSettings_GetVolumetricFogVolumeSize(); } }
      set { unsafe { InternalCalls.RenderSettings_SetVolumetricFogVolumeSize(value); } }
    }

    /// <summary>
    /// Volumetric fog slices in depth, 16 to 256.
    /// Changes the open project's value, like Project Settings &gt; Rendering.
    /// </summary>
    public static uint VolumetricFogVolumeDepth
    {
      get { unsafe { return InternalCalls.RenderSettings_GetVolumetricFogVolumeDepth(); } }
      set { unsafe { InternalCalls.RenderSettings_SetVolumetricFogVolumeDepth(value); } }
    }

    /// <summary>
    /// Whether the volumetric fog is blurred, which smooths it at a small cost.
    /// Changes the open project's value, like Project Settings &gt; Rendering.
    /// </summary>
    public static bool VolumetricFogFilter
    {
      get { unsafe { return InternalCalls.RenderSettings_GetVolumetricFogFilter(); } }
      set { unsafe { InternalCalls.RenderSettings_SetVolumetricFogFilter(value); } }
    }

  } // class RenderSettings

} // namespace Sbx.Core
