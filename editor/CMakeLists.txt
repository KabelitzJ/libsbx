project(editor VERSION 0.1.0 LANGUAGES CXX)

message(STATUS "Configuring ${PROJECT_NAME}...")

add_executable(${PROJECT_NAME})

target_sources(
  ${PROJECT_NAME}
  PRIVATE
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/application.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/editor_camera.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/editor_module.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/editor_ui_layer.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/scene_persistence.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/viewport_window.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/editor_state.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/editor_actions.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/surface_raycast.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/viewport_placement.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/node_actions.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/editor_preferences.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/editor.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/memory.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/play_mode_controller.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/commands/command_stack.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/commands/composite_command.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/commands/scene_commands.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/commands/script_commands.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/hierarchy_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/hierarchy_reparent.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/hierarchy_prefab_menu.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/inspector_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/inspector_asset_pickers.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/inspector_component_sections.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/inspector_component_registry.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/inspector_script_section.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/inspector_asset_editors.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/inspector_prefab_edit.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/asset_metadata.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/asset_browser_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/asset_browser_tree_view.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/asset_browser_grid_view.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/asset_browser_file_ops.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/asset_browser_import_queue.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/import_settings_editor.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/import_window.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/asset_watcher.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/thumbnail_cache.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/logger_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/history_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/animation_graph_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/shader_graph_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/shader_graph_preview_renderer.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/shader_graph_node_preview_manager.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/navigation_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/project_settings_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/build_settings_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/build_pipeline.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/preferences_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/statistics_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/panels/scene_renderer_panel.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/viewport_camera.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/viewport_transform_gizmo.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/viewport_view_gizmo.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/viewport_overlays.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/viewport_picking.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/probe_baking.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/widgets/vector_fields.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/widgets/layer_fields.cpp"
)

target_include_directories(${PROJECT_NAME} PRIVATE ${PROJECT_SOURCE_DIR})

target_link_libraries(
  ${PROJECT_NAME}
  PRIVATE
    libsbx::libsbx
    imgui-node-editor::imgui-node-editor
    imguizmo::imguizmo
    implot::implot
)

sbx_target_set_compiler_warnings(${PROJECT_NAME})

nethost_copy_runtime(${PROJECT_NAME})

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
