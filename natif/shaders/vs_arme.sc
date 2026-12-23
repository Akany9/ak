$input a_position, a_normal, a_texcoord0, a_color0, i_data0, i_data1, i_data2, i_data3
$output v_monde, v_uv, v_color0, v_normale, v_perso, v_splat
// Armes, viseurs, grenades, douilles, sangles : trois lignes de matrice, puis clarté, chaleur, usure. Sommet : occlusion, arête, couche, genre × 16 + métal × 15.
#include <bgfx_shader.sh>
void main() {
  vec4 q = vec4(a_position, 1.0); vec3 m = vec3(dot(i_data0, q), dot(i_data1, q), dot(i_data2, q)); float code = floor(a_color0.w * 255.0 + 0.5), genre = floor(code / 16.0);
  v_monde = m; v_uv = a_texcoord0; v_color0 = vec4(a_color0.xy, 0.0, 1.0); v_perso = i_data3; v_splat = vec4(genre, (code - genre * 16.0) / 15.0, floor(a_color0.z * 255.0 + 0.5), 0.0);
  v_normale = normalize(vec3(dot(i_data0.xyz, a_normal.xyz), dot(i_data1.xyz, a_normal.xyz), dot(i_data2.xyz, a_normal.xyz))); gl_Position = mul(u_viewProj, vec4(m, 1.0));
}
