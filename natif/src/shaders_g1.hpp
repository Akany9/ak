// Shaders embarqués : en-têtes générés à la construction par bgfx shaderc (bgfx_compile_shaders ... AS_HEADERS), un
// tableau par profil (glsl, essl, spv, dxbc, dxil, mtl). embedded_shader.h choisit le bon selon le moteur de rendu.
#pragma once
#ifndef BGFX_PLATFORM_SUPPORTS_WGSL
#define BGFX_PLATFORM_SUPPORTS_WGSL 0   // profil wgsl compilé seulement avec le moteur WebGPU (BGFX_CONFIG_RENDERER_WEBGPU)
#endif
#if !defined(_WIN32)   // profils Direct3D (dxbc / dxil) compilés seulement sous Windows (voir bgfx_compile_shaders)
#define BGFX_PLATFORM_SUPPORTS_DXBC 0
#define BGFX_PLATFORM_SUPPORTS_DXIL 0
#endif
#include <bgfx/embedded_shader.h>

#if BGFX_PLATFORM_SUPPORTS_GLSL
#include "glsl/vs_terrain.sc.bin.h"
#include "glsl/fs_terrain.sc.bin.h"
#include "glsl/vs_instance.sc.bin.h"
#include "glsl/fs_instance.sc.bin.h"
#include "glsl/vs_couleur.sc.bin.h"
#include "glsl/fs_couleur.sc.bin.h"
#include "glsl/vs_imgui.sc.bin.h"
#include "glsl/fs_imgui.sc.bin.h"
#include "glsl/fs_outline.sc.bin.h"
#include "glsl/vs_ecran.sc.bin.h"
#include "glsl/fs_thermal.sc.bin.h"
#include "glsl/fs_copie.sc.bin.h"
#include "glsl/vs_perso.sc.bin.h"
#include "glsl/fs_perso.sc.bin.h"
#include "glsl/vs_perso_contour.sc.bin.h"
#include "glsl/vs_arme.sc.bin.h"
#include "glsl/fs_arme.sc.bin.h"
#include "glsl/vs_vehicule.sc.bin.h"
#include "glsl/fs_vehicule.sc.bin.h"
#include "glsl/fs_ombre.sc.bin.h"
#include "glsl/vs_particule.sc.bin.h"
#include "glsl/fs_particule.sc.bin.h"
#include "glsl/fs_visee.sc.bin.h"
#endif
#if BGFX_PLATFORM_SUPPORTS_ESSL
#include "essl/vs_terrain.sc.bin.h"
#include "essl/fs_terrain.sc.bin.h"
#include "essl/vs_instance.sc.bin.h"
#include "essl/fs_instance.sc.bin.h"
#include "essl/vs_couleur.sc.bin.h"
#include "essl/fs_couleur.sc.bin.h"
#include "essl/vs_imgui.sc.bin.h"
#include "essl/fs_imgui.sc.bin.h"
#include "essl/fs_outline.sc.bin.h"
#include "essl/vs_ecran.sc.bin.h"
#include "essl/fs_thermal.sc.bin.h"
#include "essl/fs_copie.sc.bin.h"
#include "essl/vs_perso.sc.bin.h"
#include "essl/fs_perso.sc.bin.h"
#include "essl/vs_perso_contour.sc.bin.h"
#include "essl/vs_arme.sc.bin.h"
#include "essl/fs_arme.sc.bin.h"
#include "essl/vs_vehicule.sc.bin.h"
#include "essl/fs_vehicule.sc.bin.h"
#include "essl/fs_ombre.sc.bin.h"
#include "essl/vs_particule.sc.bin.h"
#include "essl/fs_particule.sc.bin.h"
#include "essl/fs_visee.sc.bin.h"
#endif
#if BGFX_PLATFORM_SUPPORTS_SPIRV
#include "spirv/vs_terrain.sc.bin.h"
#include "spirv/fs_terrain.sc.bin.h"
#include "spirv/vs_instance.sc.bin.h"
#include "spirv/fs_instance.sc.bin.h"
#include "spirv/vs_couleur.sc.bin.h"
#include "spirv/fs_couleur.sc.bin.h"
#include "spirv/vs_imgui.sc.bin.h"
#include "spirv/fs_imgui.sc.bin.h"
#include "spirv/fs_outline.sc.bin.h"
#include "spirv/vs_ecran.sc.bin.h"
#include "spirv/fs_thermal.sc.bin.h"
#include "spirv/fs_copie.sc.bin.h"
#include "spirv/vs_perso.sc.bin.h"
#include "spirv/fs_perso.sc.bin.h"
#include "spirv/vs_perso_contour.sc.bin.h"
#include "spirv/vs_arme.sc.bin.h"
#include "spirv/fs_arme.sc.bin.h"
#include "spirv/vs_vehicule.sc.bin.h"
#include "spirv/fs_vehicule.sc.bin.h"
#include "spirv/fs_ombre.sc.bin.h"
#include "spirv/vs_particule.sc.bin.h"
#include "spirv/fs_particule.sc.bin.h"
#include "spirv/fs_visee.sc.bin.h"
#endif
#if BGFX_PLATFORM_SUPPORTS_DXBC
#include "dxbc/vs_terrain.sc.bin.h"
#include "dxbc/fs_terrain.sc.bin.h"
#include "dxbc/vs_instance.sc.bin.h"
#include "dxbc/fs_instance.sc.bin.h"
#include "dxbc/vs_couleur.sc.bin.h"
#include "dxbc/fs_couleur.sc.bin.h"
#include "dxbc/vs_imgui.sc.bin.h"
#include "dxbc/fs_imgui.sc.bin.h"
#include "dxbc/fs_outline.sc.bin.h"
#include "dxbc/vs_ecran.sc.bin.h"
#include "dxbc/fs_thermal.sc.bin.h"
#include "dxbc/fs_copie.sc.bin.h"
#include "dxbc/vs_perso.sc.bin.h"
#include "dxbc/fs_perso.sc.bin.h"
#include "dxbc/vs_perso_contour.sc.bin.h"
#include "dxbc/vs_arme.sc.bin.h"
#include "dxbc/fs_arme.sc.bin.h"
#include "dxbc/vs_vehicule.sc.bin.h"
#include "dxbc/fs_vehicule.sc.bin.h"
#include "dxbc/fs_ombre.sc.bin.h"
#include "dxbc/vs_particule.sc.bin.h"
#include "dxbc/fs_particule.sc.bin.h"
#include "dxbc/fs_visee.sc.bin.h"
#endif
#if BGFX_PLATFORM_SUPPORTS_DXIL
#include "dxil/vs_terrain.sc.bin.h"
#include "dxil/fs_terrain.sc.bin.h"
#include "dxil/vs_instance.sc.bin.h"
#include "dxil/fs_instance.sc.bin.h"
#include "dxil/vs_couleur.sc.bin.h"
#include "dxil/fs_couleur.sc.bin.h"
#include "dxil/vs_imgui.sc.bin.h"
#include "dxil/fs_imgui.sc.bin.h"
#include "dxil/fs_outline.sc.bin.h"
#include "dxil/vs_ecran.sc.bin.h"
#include "dxil/fs_thermal.sc.bin.h"
#include "dxil/fs_copie.sc.bin.h"
#include "dxil/vs_perso.sc.bin.h"
#include "dxil/fs_perso.sc.bin.h"
#include "dxil/vs_perso_contour.sc.bin.h"
#include "dxil/vs_arme.sc.bin.h"
#include "dxil/fs_arme.sc.bin.h"
#include "dxil/vs_vehicule.sc.bin.h"
#include "dxil/fs_vehicule.sc.bin.h"
#include "dxil/fs_ombre.sc.bin.h"
#include "dxil/vs_particule.sc.bin.h"
#include "dxil/fs_particule.sc.bin.h"
#include "dxil/fs_visee.sc.bin.h"
#endif
#if BGFX_PLATFORM_SUPPORTS_METAL
#include "metal/vs_terrain.sc.bin.h"
#include "metal/fs_terrain.sc.bin.h"
#include "metal/vs_instance.sc.bin.h"
#include "metal/fs_instance.sc.bin.h"
#include "metal/vs_couleur.sc.bin.h"
#include "metal/fs_couleur.sc.bin.h"
#include "metal/vs_imgui.sc.bin.h"
#include "metal/fs_imgui.sc.bin.h"
#include "metal/fs_outline.sc.bin.h"
#include "metal/vs_ecran.sc.bin.h"
#include "metal/fs_thermal.sc.bin.h"
#include "metal/fs_copie.sc.bin.h"
#include "metal/vs_perso.sc.bin.h"
#include "metal/fs_perso.sc.bin.h"
#include "metal/vs_perso_contour.sc.bin.h"
#include "metal/vs_arme.sc.bin.h"
#include "metal/fs_arme.sc.bin.h"
#include "metal/vs_vehicule.sc.bin.h"
#include "metal/fs_vehicule.sc.bin.h"
#include "metal/fs_ombre.sc.bin.h"
#include "metal/vs_particule.sc.bin.h"
#include "metal/fs_particule.sc.bin.h"
#include "metal/fs_visee.sc.bin.h"
#endif

namespace g1shaders {
static const bgfx::EmbeddedShader liste[] = {
  BGFX_EMBEDDED_SHADER(vs_terrain), BGFX_EMBEDDED_SHADER(fs_terrain), BGFX_EMBEDDED_SHADER(vs_instance), BGFX_EMBEDDED_SHADER(fs_instance),
  BGFX_EMBEDDED_SHADER(vs_couleur), BGFX_EMBEDDED_SHADER(fs_couleur), BGFX_EMBEDDED_SHADER(vs_imgui), BGFX_EMBEDDED_SHADER(fs_imgui),
  BGFX_EMBEDDED_SHADER(fs_outline), BGFX_EMBEDDED_SHADER(vs_ecran), BGFX_EMBEDDED_SHADER(fs_thermal), BGFX_EMBEDDED_SHADER(fs_copie),
  BGFX_EMBEDDED_SHADER(vs_perso), BGFX_EMBEDDED_SHADER(fs_perso), BGFX_EMBEDDED_SHADER(vs_perso_contour),
  BGFX_EMBEDDED_SHADER(vs_arme), BGFX_EMBEDDED_SHADER(fs_arme), BGFX_EMBEDDED_SHADER(vs_vehicule), BGFX_EMBEDDED_SHADER(fs_vehicule), BGFX_EMBEDDED_SHADER(fs_ombre), BGFX_EMBEDDED_SHADER(vs_particule), BGFX_EMBEDDED_SHADER(fs_particule), BGFX_EMBEDDED_SHADER(fs_visee),
  BGFX_EMBEDDED_SHADER_END()};
inline bgfx::ProgramHandle programme(const char* vs, const char* fs) {
  bgfx::RendererType::Enum t = bgfx::getRendererType();
  return bgfx::createProgram(bgfx::createEmbeddedShader(liste, t, vs), bgfx::createEmbeddedShader(liste, t, fs), true);
}
}  // namespace g1shaders
