namespace Sbx.Core
{

  /** Global rendering toggles (see the native scene_renderer_module). Not a Component -- these apply to the whole scene, not one node. */
  public static class RenderSettings
  {

    /** Draws opaque geometry as wireframe instead of filled triangles. Off by default. */
    public static bool WireframeEnabled
    {
      get { unsafe { return InternalCalls.RenderSettings_GetWireframeEnabled(); } }
      set { unsafe { InternalCalls.RenderSettings_SetWireframeEnabled(value); } }
    }

    /**
     * MSAA samples per pixel: 1 (off), 2, 4 or 8. Clamped to what the GPU supports. Changing it
     * rebuilds the renderer's targets and pipelines next frame, so expect a hitch -- a settings menu
     * thing, not a per-frame one. Changes the open project's value, like Project Settings > Rendering.
     */
    public static uint MsaaSamples
    {
      get { unsafe { return InternalCalls.RenderSettings_GetMsaaSamples(); } }
      set { unsafe { InternalCalls.RenderSettings_SetMsaaSamples(value); } }
    }

    /**
     * How much on-screen error a mesh's simplified detail levels may show before the renderer uses them: above 1 keeps detail
     * longer, below 1 switches to coarser levels sooner. Changes the open project's value, like Project Settings > Rendering.
     */
    public static float LodBias
    {
      get { unsafe { return InternalCalls.RenderSettings_GetLodBias(); } }
      set { unsafe { InternalCalls.RenderSettings_SetLodBias(value); } }
    }

    /**
     * Whether the camera skips meshes hidden behind what it drew last frame. Changes the open project's value, like Project Settings > Rendering.
     */
    public static bool OcclusionCulling
    {
      get { unsafe { return InternalCalls.RenderSettings_GetOcclusionCulling(); } }
      set { unsafe { InternalCalls.RenderSettings_SetOcclusionCulling(value); } }
    }

    /**
     * Volumetric fog froxels across the screen, 16 to 256; more is sharper and costs more. Changes the open project's value, like Project Settings > Rendering.
     */
    public static uint VolumetricFogVolumeSize
    {
      get { unsafe { return InternalCalls.RenderSettings_GetVolumetricFogVolumeSize(); } }
      set { unsafe { InternalCalls.RenderSettings_SetVolumetricFogVolumeSize(value); } }
    }

    /**
     * Volumetric fog slices in depth, 16 to 256. Changes the open project's value, like Project Settings > Rendering.
     */
    public static uint VolumetricFogVolumeDepth
    {
      get { unsafe { return InternalCalls.RenderSettings_GetVolumetricFogVolumeDepth(); } }
      set { unsafe { InternalCalls.RenderSettings_SetVolumetricFogVolumeDepth(value); } }
    }

    /**
     * Whether the volumetric fog is blurred, which smooths it at a small cost. Changes the open project's value, like Project Settings > Rendering.
     */
    public static bool VolumetricFogFilter
    {
      get { unsafe { return InternalCalls.RenderSettings_GetVolumetricFogFilter(); } }
      set { unsafe { InternalCalls.RenderSettings_SetVolumetricFogFilter(value); } }
    }

  } // class RenderSettings

} // namespace Sbx.Core
