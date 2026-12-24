$input v_monde, v_uv, v_color0, v_normale, v_perso
#include <bgfx_shader.sh>
#include "lueurs.sh"
SAMPLER2D(s_couleur, 1); SAMPLER2D(s_normale, 2);
uniform vec4 u_soleil, u_couleurSoleil, u_ciel, u_sol, u_brouillard, u_oeil, u_params, u_mode;
void main() {
  if (u_mode.x > 0.5) { gl_FragColor = vec4(v_perso.yyy, 1.0 / max(0.1, length(v_monde - u_oeil.xyz))); return; }   // FLIR : température
  vec3 vue = u_oeil.xyz - v_monde, dx = dFdx(v_monde), dy = dFdy(v_monde), g = cross(dx, dy); if (dot(g, vue) < 0.0) g = -g;
  vec3 n = dot(v_normale, v_normale) > 1e-6 ? normalize(v_normale) : dot(g, g) > 1e-30 ? g * inversesqrt(dot(g, g)) : vec3(0.0, 1.0, 0.0);   // couture : deux normales opposées s'annulent
  if (dot(n, g) < 0.0) n = -n;                // envers d'un tissu
  vec2 ux = dFdx(v_uv), uy = dFdy(v_uv); vec3 py = cross(dy, n), px = cross(n, dx), t = py * ux.x + px * uy.x, b = py * ux.y + px * uy.y; float k = max(dot(t, t), dot(b, b));   // repère tangent par les dérivées
  vec2 r = texture2D(s_normale, v_uv).xy * 2.0 - 1.0; r *= step(vec2_splat(0.012), abs(r));
  if (k > 1e-20) { float f = inversesqrt(k); n = normalize(t * f * r.x + b * f * r.y + n * sqrt(max(0.05, 1.0 - dot(r, r)))); }
  vec3 c = pow(texture2D(s_couleur, v_uv).xyz, vec3_splat(2.2)) * v_color0.xyz * v_perso.x, s = normalize(u_soleil.xyz);
  float jour = ombre(v_monde, n), lambert = max(dot(n, s), 0.0) * jour; vec3 lum = u_couleurSoleil.xyz * lambert + mix(u_sol.xyz, u_ciel.xyz, n.y * 0.5 + 0.5) + u_couleurSoleil.xyz * 0.12 * (1.0 - jour) + lueurs(v_monde, n);
  c = pow(c, vec3_splat(1.0 / 2.2)) * lum;                                    // le reste de la scène est éclairé dans l'espace de l'écran : même règle ici
  vec3 h = normalize(s + normalize(vue)); c += u_couleurSoleil.xyz * (pow(max(dot(n, h), 0.0), 24.0) * 0.06 * lambert);
  c = clamp(c, vec3_splat(0.0), vec3_splat(1.5));                               // tissu, cuir et peau : jamais une source de lumière
  gl_FragColor = vec4(mix(c, u_brouillard.xyz, 1.0 - exp(-length(vue) * u_params.z)), 1.0 / max(0.1, length(vue)));
}
