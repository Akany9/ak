$input v_monde, v_uv, v_color0, v_normale, v_perso, v_splat, v_local, v_nlocal
// Carte d'ombre : seule la profondeur est écrite ; un morceau d'appareil n'a que l'ombre de sa boîte.
#include <bgfx_shader.sh>
SAMPLER2D(s_etat, 3);
void main() { if (v_perso.w < 0.5) { float r = (floor(v_color0.w + 0.5) + 0.5) / 256.0; vec3 lo = texture2DLod(s_etat, vec2(78.5 / 80.0, r), 0.0).xyz, hi = texture2DLod(s_etat, vec2(79.5 / 80.0, r), 0.0).xyz; if (any(lessThan(v_local, lo)) || any(greaterThan(v_local, hi))) discard; } gl_FragColor = vec4_splat(1.0); }
