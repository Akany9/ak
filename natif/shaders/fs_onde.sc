$input v_monde, v_uv, v_color0, v_perso, v_splat, v_texcoord0, v_local, v_nlocal
// Réfraction : l'air chauffé ou comprimé déplace l'image. Écrit un décalage d'écran, lu par fs_assemblage.sc. Forces EXTRAITES des matériaux de Crysis (RefrBumpScale : 0,1 onde de choc, 0,01 air chaud d'un réacteur).
#include <bgfx_shader.sh>
SAMPLER2D(s_scene, 0);
uniform vec4 u_oeil, u_soleil, u_couleurSoleil, u_ciel, u_sol, u_brouillard, u_params, u_mode, u_image[4];
float h2(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float bruit(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1.0, 0.0)), f.x), mix(h2(i + vec2(0.0, 1.0)), h2(i + vec2(1.0, 1.0)), f.x), f.y); }
void main() {
  float d = length(v_uv), force = v_splat.x, a = v_color0.w, prof = texture2D(s_scene, gl_FragCoord.xy * u_viewTexel.xy).w, ici = length(v_monde - u_oeil.xyz); if (d > 1.0 || prof * ici > 1.02) discard; vec2 o;
  if (force > 0.05) { float t = smoothstep(0.55, 0.86, d) * (1.0 - smoothstep(0.86, 1.0, d)); o = -v_texcoord0 / max(d, 1e-3) * t * force * 0.55; }                                    // onde : une coquille, l'image se tasse vers le bord
  else { vec2 q = v_uv * 3.5 + vec2(v_perso.z * 57.0, v_perso.z * 23.0) + vec2(0.0, -u_image[0].w * 3.0); float b = 1.0 - d; o = (vec2(bruit(q), bruit(q + 17.3)) + vec2(bruit(q * 2.3 + 5.0), bruit(q * 2.3 + 41.0)) * 0.5 - 0.75) * b * b * force * 1.6; }   // air chaud : bulles qui montent
  gl_FragColor = vec4(o * a * vec2(1.0, u_image[1].w), 0.0, 1.0);
}
