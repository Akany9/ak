$input a_position, a_normal, a_texcoord0, a_color0, i_data0, i_data1, i_data2, i_data3, i_data4
$output v_monde, v_uv, v_color0, v_normale, v_perso, v_splat, v_local, v_nlocal
// Véhicules : une pièce par lot. i_data0-2 : pièce → monde ; i_data3 : couleur, rang dans s_etat ; i_data4 : drapeaux, altitude du centre de la pièce (roue) ou -1, chaleur FLIR, écrasement du pneu.
// La tôle suit le treillis de la physique : 3 × 3 × 8 nœuds, lus dans s_etat (une ligne par véhicule : 72 nœuds, puis l'état en 72 à 77).
#include <bgfx_shader.sh>
SAMPLER2D(s_etat, 3);
vec4 etat(float c, float r) { return texture2DLod(s_etat, vec2((c + 0.5) / 80.0, (r + 0.5) / 256.0), 0.0); }
void main() {
  vec3 p = a_position; float r = i_data3.w; vec3 e = vec3_splat(0.0); float froisse = 0.0;
  if (i_data4.y < 0.0) {
    vec4 b = etat(74.0, r), g = etat(75.0, r);   // l h zAvant L ; garde, déformé
    if (g.y > 0.5) {
      float x = clamp(1.0 - p.x * 2.0 / b.x, 0.0, 1.999), y = clamp((p.y - g.x - 0.05) / max(0.1, b.y * 0.97 - g.x - 0.05) * 2.0, 0.0, 1.999), z = clamp((b.z - p.z) * 7.0 / b.w, 0.0, 6.999), x0 = floor(x), y0 = floor(y), z0 = floor(z), fx = x - x0, fy = y - y0, fz = z - z0, k = x0 + 3.0 * (y0 + 3.0 * z0);   // comme Parc::champ
      vec3 a0 = mix(mix(etat(k, r).xyz, etat(k + 1.0, r).xyz, fx), mix(etat(k + 3.0, r).xyz, etat(k + 4.0, r).xyz, fx), fy), a1 = mix(mix(etat(k + 9.0, r).xyz, etat(k + 10.0, r).xyz, fx), mix(etat(k + 12.0, r).xyz, etat(k + 13.0, r).xyz, fx), fy);
      e = mix(a0, a1, fz); froisse = length(e); float s = min(froisse, 0.35); e += (vec3(sin(p.y * 23.0 + p.z * 9.0), sin(p.x * 17.0 + p.z * 21.0), sin(p.x * 19.0 + p.y * 13.0)) * 0.5 + vec3(sin(p.z * 47.0), sin(p.x * 41.0 + p.y * 31.0), sin(p.y * 53.0)) * 0.22) * s * 0.13;   // plis entre les nœuds
    }
  } else if (i_data4.w > 0.0) p.y = max(p.y, -i_data4.w);   // pneu à plat : la semelle s'écrase (roue déjà tournée par la matrice : voir rendu_vehicules.cpp)
  vec4 q = vec4(p + e, 1.0); vec3 m = vec3(dot(i_data0, q), dot(i_data1, q), dot(i_data2, q));
  v_monde = m; v_uv = a_texcoord0; v_color0 = i_data3; v_local = p; v_nlocal = a_normal.xyz; v_splat = vec4(a_color0.xy, floor(a_color0.z * 255.0 + 0.5), i_data4.y < 0.0 ? p.y : i_data4.y); v_perso = vec4(i_data4.x, froisse, i_data4.z, i_data4.y < 0.0 ? 0.0 : 1.0);
  v_normale = normalize(vec3(dot(i_data0.xyz, a_normal.xyz), dot(i_data1.xyz, a_normal.xyz), dot(i_data2.xyz, a_normal.xyz))); gl_Position = mul(u_viewProj, vec4(m, 1.0));
}
