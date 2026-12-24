$input v_monde, v_uv, v_color0, v_normale, v_perso, v_splat, v_local, v_nlocal
// Carte d'ombre : seule la profondeur est écrite.
#include <bgfx_shader.sh>
void main() { gl_FragColor = vec4_splat(1.0); }
