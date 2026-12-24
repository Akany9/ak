$input a_position, i_data0, i_data1, i_data2, i_data3
$output v_monde, v_uv, v_color0, v_perso
// Disque de rotor ou d'hélice. i_data0 : centre, rayon ; 1 : première pale, nombre de pales ; 2 : perpendiculaire dans le plan, corde (m) ; 3 : arc balayé pendant la pose (rad, signé), moyeu, opacité, éclairage.
#include <bgfx_shader.sh>
void main() { vec3 m = i_data0.xyz + (i_data1.xyz * a_position.x + i_data2.xyz * a_position.y) * i_data0.w; v_monde = m; v_uv = a_position.xy; v_color0 = i_data3; v_perso = vec4(i_data1.w, i_data2.w, i_data0.w, 0.0); gl_Position = mul(u_viewProj, vec4(m, 1.0)); }
