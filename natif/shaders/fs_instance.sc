$input v_monde, v_color0
#include <bgfx_shader.sh>
#include "lueurs.sh"
uniform vec4 u_soleil, u_couleurSoleil, u_ciel, u_sol, u_brouillard, u_oeil, u_params, u_mode;
#include "grille.sh"
void main() {
  if (u_mode.x > 0.5) { gl_FragColor = vec4(v_color0.xxx, 1.0 / max(0.1, length(v_monde - u_oeil.xyz))); return; }   // FLIR : la couleur d'instance porte la température
  vec3 n = normalize(cross(dFdx(v_monde), dFdy(v_monde)));   // facettes plates
  if (dot(n, u_oeil.xyz - v_monde) < 0.0) n = -n;
  float lambert = max(dot(n, normalize(u_soleil.xyz)), 0.0) * ombre(v_monde, n);
  vec3 t = v_color0.xyz; if (u_mode.y > 0.5 && v_color0.w > 0.9998) t = grilleMur(v_monde, n, t);
  vec3 c = t * (u_couleurSoleil.xyz * lambert + mix(u_sol.xyz, u_ciel.xyz, max(n.y * 0.5 + 0.5, u_mode.y > 0.5 ? 0.38 : 0.12)) + lueurs(v_monde, n));
  float d = length(v_monde - u_oeil.xyz);
  gl_FragColor = vec4(mix(c, u_brouillard.xyz, 1.0 - exp(-d * u_params.z)), v_color0.w > 0.999 ? 1.0 / max(d, 0.1) : v_color0.w);
}
