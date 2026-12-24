$input v_monde, v_uv, v_color0, v_perso, v_splat, v_texcoord0, v_local, v_nlocal
// Réfraction : l'air chauffé ou comprimé déplace l'image. Écrit un décalage d'écran, lu par fs_assemblage.sc : la pente vient de l'image du jeu (alpha et vert : normale ; rouge : contour), sa force et sa courbe aussi.
#include <bgfx_shader.sh>
SAMPLER2D(s_scene, 0); SAMPLER2D(s_atlas, 1);
uniform vec4 u_oeil, u_soleil, u_couleurSoleil, u_ciel, u_sol, u_brouillard, u_params, u_mode, u_image[4];
void main() {
  float prof = texture2D(s_scene, gl_FragCoord.xy * u_viewTexel.xy).w, ici = length(v_monde - u_oeil.xyz); if (prof * ici > 1.02) discard; vec4 t = texture2D(s_atlas, v_local.xy); vec2 o = (t.wy * 2.0 - 1.0) * t.x * v_splat.w * v_color0.w * 0.05;
  gl_FragColor = vec4(o * vec2(1.0, u_image[1].w), 0.0, 1.0);
}
