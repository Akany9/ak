$input a_position, a_normal, a_texcoord0, a_color0, a_indices, a_weight, i_data0, i_data1
$output v_monde, v_uv, v_color0, v_normale, v_perso
#include <bgfx_shader.sh>
#include "perso.sh"
void main() {
  vec3 m, n; perso(i_data0, a_indices, a_weight, a_position, a_normal.xyz, m, n);
  v_monde = m; v_normale = n; v_uv = a_texcoord0; v_perso = vec4(i_data0.zw, 0.0, 0.0);
  v_color0 = vec4(pow(a_color0.xyz, vec3_splat(2.2)) * mix(vec3_splat(1.0), pow(i_data1.xyz, vec3_splat(2.2)), a_color0.w), 1.0);
  gl_Position = mul(u_viewProj, vec4(m, 1.0));
}
