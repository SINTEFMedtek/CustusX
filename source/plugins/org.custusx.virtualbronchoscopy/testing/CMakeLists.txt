
if(BUILD_TESTING)

    set(CX_TEST_CATCH_org_custusx_virtualbronchoscopy_MOC_SOURCE_FILES
    )
    set(CX_TEST_CATCH_org_custusx_virtualbronchoscopy_SOURCE_FILES
        cxtestVBcameraPath.cpp
        cxtestExportDummyClassForLinkingOnWindowsInLibWithoutExportedClass.cpp
        )

    qt5_wrap_cpp(CX_TEST_CATCH_org_custusx_virtualbronchoscopy_MOC_SOURCE_FILES ${CX_TEST_CATCH_org_custusx_virtualbronchoscopy_MOC_SOURCE_FILES})
    add_library(cxtest_org_custusx_virtualbronchoscopy ${CX_TEST_CATCH_org_custusx_virtualbronchoscopy_SOURCE_FILES} ${CX_TEST_CATCH_org_custusx_virtualbronchoscopy_MOC_SOURCE_FILES})
    include(GenerateExportHeader)
    generate_export_header(cxtest_org_custusx_virtualbronchoscopy)
    target_include_directories(cxtest_org_custusx_virtualbronchoscopy
        PUBLIC
        .
        ${CMAKE_CURRENT_BINARY_DIR}
        ${org_custusx_virtualbronchoscopy_BINARY_DIR}
    )
    target_link_libraries(
        cxtest_org_custusx_virtualbronchoscopy
        PRIVATE
        cxtestUtilities
        cxResource
        org_custusx_virtualbronchoscopy
        cxCatch
    )
    cx_add_tests_to_catch(cxtest_org_custusx_virtualbronchoscopy)

endif(BUILD_TESTING)
