$input a_position, i_data0, i_data1, i_data2, i_data3, i_data4
$output v_monde, v_uv, v_color0, v_perso, v_splat, v_texcoord0, v_local, v_nlocal
// Particules : i_data0 centre, éclat (ou échelle d'émission, ou force de réfraction) ; 1 couleur, opacité ; 2 demi-côté x, code (fondu × 255 + additif × 255 × 256 + émission × 65536) ; 3 demi-côté y, case de l'atlas (largeur × 4096 + hauteur) ; 4 coins de l'image courante et de la suivante.
#include <bgfx_shader.sh>
uniform vec4 u_atlas;
void main() {
  vec2 p = a_position.xy; vec3 m = i_data0.xyz + i_data2.xyz * p.x + i_data3.xyz * p.y; float code = i_data2.w, emi = floor(code / 65536.0), add = floor((code - emi * 65536.0) / 256.0), fon = code - emi * 65536.0 - add * 256.0, dx = floor(i_data3.w / 4096.0);
  vec2 cote = vec2(dx, i_data3.w - dx * 4096.0), marge = min(vec2_splat(4.0), cote / 32.0), t = (vec2(p.x, -p.y) * 0.5 + 0.5) * (cote - 2.0 * marge) + marge; v_monde = m; v_uv = p; v_color0 = i_data1; v_perso = vec4(length(i_data2.xyz), emi, add / 255.0, fon / 255.0); v_splat = vec4(normalize(i_data3.xyz + vec3(0.0, 1e-5, 0.0)), i_data0.w); v_texcoord0 = vec2(0.0, 0.0);
  v_local = vec3((i_data4.xy + t) * u_atlas.xy, 0.0); v_nlocal = vec3((i_data4.zw + t) * u_atlas.xy, 0.0); gl_Position = mul(u_viewProj, vec4(m, 1.0));
}
