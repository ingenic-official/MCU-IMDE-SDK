# Algorithm components: TNPU vision and audio algorithm packages.

set(_algo "${CMAKE_CURRENT_LIST_DIR}/g32s10")

set(_pub_libs
    "${_algo}/TNPU/public/lib/liburanus_core.a"
    "${_algo}/TNPU/public/lib/liburanus_tensor.a"
    "${_algo}/TNPU/public/lib/liburanus_extend.a"
    # Register libm with the component libraries because the vendor archives use
    # math functions such as fabsf, round, powf, exp, fminf and fmaxf. The SDK
    # link group includes the C runtime but not libm.
    m)

# ---- Public base: enable separately when only the uranus runtime is needed ----
imde_component_register(NAME algorithm_public
    SRCS "${CMAKE_CURRENT_LIST_DIR}/tnpu_os_port.c"
    LIBS ${_pub_libs}
    INCLUDE_DIRS
        "${_algo}/TNPU/public/include")

# ---- VOXA audio 3A -----------------------------------------------------------
if(CONFIG_COMPONENT_ALGORITHM_VOXA)
    # libvoxa.a calls powf/sinf/logf/... and the SDK link group does not add
    # libm on its own, so register it together with the archive.
    imde_component_register(NAME algorithm_voxa
        LIBS
            "${_algo}/voxa/lib/g32/libvoxa.a"
            m
        INCLUDE_DIRS "${_algo}/voxa/include")
endif()

# ---- TTS speech synthesis ----------------------------------------------------
if(CONFIG_COMPONENT_ALGORITHM_TTS)
    set(_tts_dir "${_algo}/TNPU/tts")
    imde_component_register(NAME algorithm_tts
        LIBS
            "${_tts_dir}/lib/libtts.a"
        REQUIRES algorithm_public)
endif()

# ---- TNPU vision algorithm modules -------------------------------------------
if(CONFIG_COMPONENT_ALGORITHM_FACE)
    imde_component_register(NAME algorithm_face
        LIBS
            "${_algo}/TNPU/face/lib/libfaceCap_inf.a"
            "${_algo}/TNPU/face/lib/libfaceRec.a"
            "${_algo}/TNPU/face/lib/libface_liveness.a"
        INCLUDE_DIRS "${_algo}/TNPU/face/include"
        REQUIRES algorithm_public)
endif()

# ---- TNPU audio algorithm modules -------------------------------------------
if(CONFIG_COMPONENT_ALGORITHM_KWS)
    set(_kws_dir "${_algo}/TNPU/kws")
    # App consumers use these paths for the per-source include and model staging.
    set(IMDE_KWS_INCLUDE_DIR "${_kws_dir}/include")
    set(IMDE_KWS_MODEL_DIR "${_kws_dir}/model")
    imde_component_register(NAME algorithm_kws
        LIBS "${_kws_dir}/lib/libkws.a"
        INCLUDE_DIRS "${IMDE_KWS_INCLUDE_DIR}"
        REQUIRES algorithm_public)
endif()

if(CONFIG_COMPONENT_ALGORITHM_MULTI_OBJ)
    imde_component_register(NAME algorithm_multi_obj_det
        LIBS
            ${_pub_libs}
            "${_algo}/TNPU/multi_obj_det/lib/libmultiobjectDet_inf.a"
        INCLUDE_DIRS "${_algo}/TNPU/multi_obj_det/include"
        REQUIRES algorithm_public)
endif()
