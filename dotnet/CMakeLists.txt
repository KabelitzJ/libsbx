set(SBX_DOTNET_SRC_DIR ${PROJECT_SOURCE_DIR}/dotnet)
set(SBX_DOTNET_STAMP ${PROJECT_BINARY_DIR}/dotnet.stamp)

file(GLOB_RECURSE SBX_DOTNET_FILES CONFIGURE_DEPENDS "${SBX_DOTNET_SRC_DIR}/*.cs" "${SBX_DOTNET_SRC_DIR}/*.csproj")
list(FILTER SBX_DOTNET_FILES EXCLUDE REGEX "/(bin|obj)/")

set(SBX_DOTNET_PUBLISH_COMMANDS)

foreach(project IN ITEMS Sbx.Managed Sbx.Core Sbx.Compiler)
  list(APPEND SBX_DOTNET_PUBLISH_COMMANDS
    COMMAND ${CMAKE_COMMAND} -E env --unset=CustomAfterMicrosoftCommonTargets --unset=CustomAfterMicrosoftCommonCrossTargetingTargets
      dotnet publish ${SBX_DOTNET_SRC_DIR}/${project}/${project}.csproj
      -c $<CONFIG>
      --self-contained false
      -p:UseAppHost=false
      -o ${SBX_DOTNET_OUT_DIR}
  )
endforeach()

add_custom_command(
  OUTPUT ${SBX_DOTNET_STAMP}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${SBX_DOTNET_OUT_DIR}
  ${SBX_DOTNET_PUBLISH_COMMANDS}
  COMMAND ${CMAKE_COMMAND} -E touch ${SBX_DOTNET_STAMP}
  DEPENDS ${SBX_DOTNET_FILES}
  WORKING_DIRECTORY ${SBX_DOTNET_SRC_DIR}
  COMMENT "Publishing Sbx.Managed, Sbx.Core and Sbx.Compiler assemblies (framework-dependent)"
  VERBATIM
)

add_custom_target(sbx_dotnet ALL DEPENDS ${SBX_DOTNET_STAMP})

install(
  DIRECTORY ${SBX_DOTNET_OUT_DIR}
  DESTINATION ${CMAKE_INSTALL_DATADIR}/libsbx
  USE_SOURCE_PERMISSIONS
  PATTERN "*.pdb" EXCLUDE
)
