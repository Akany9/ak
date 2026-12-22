$input a_position, a_normal, a_texcoord0, a_color0, a_indices, a_weight, i_data0, i_data1
$output v_color0
#include <bgfx_shader.sh>
#include "perso.sh"
uniform vec4 u_outline_params;   // x : épaisseur
void main() {
  vec3 m, n; perso(i_data0, a_indices, a_weight, a_position, a_normal.xyz, m, n);
  vec4 p = mul(u_viewProj, vec4(m, 1.0)); vec2 e = mul(u_viewProj, vec4(n, 0.0)).xy; float l = length(e);
  if (l > 1e-5) p.xy += e / l * (u_outline_params.x * p.w * 0.002);
  v_color0 = i_data1; gl_Position = p;
}
