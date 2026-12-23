$input v_monde, v_uv, v_color0, v_perso
// Flammes, fumées, étincelles, terre : formes et bruit calculés ici, aucune image. Sortie prémultipliée : une flamme ajoute, une fumée couvre. Sortes : effets.hpp.
#include <bgfx_shader.sh>
uniform vec4 u_couleurSoleil, u_ciel, u_brouillard, u_oeil, u_params, u_mode;
float h2(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float bruit(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1.0, 0.0)), f.x), mix(h2(i + vec2(0.0, 1.0)), h2(i + vec2(1.0, 1.0)), f.x), f.y); }
float nuage(vec2 p) { return bruit(p) * 0.5 + bruit(p * 2.1 + 7.0) * 0.28 + bruit(p * 4.3 + 19.0) * 0.15 + bruit(p * 9.0 + 31.0) * 0.07; }
void main() {
  float sorte = floor(v_perso.x + 0.5), age = v_perso.y, d = length(v_uv), feu = 0.0, a; vec3 c = v_color0.xyz; vec2 q = v_uv * 1.7 + vec2(v_perso.z * 37.0, v_perso.z * 91.0);
  if (sorte < 0.5) {                                                         // 0 flamme : du blanc au rouge, puis à la suie, rongée par le bruit
    float b = nuage(q + vec2(0.0, -age * 1.5)), m = clamp(1.25 - d * 1.15 - (1.0 - b) * (0.45 + age * 1.1), 0.0, 1.0); a = smoothstep(0.0, 0.25, m) * v_color0.w; float ch = clamp(m * 2.0 - age * 0.9, 0.0, 1.0);
    c = mix(mix(vec3(0.20, 0.10, 0.06), vec3(1.0, 0.38, 0.06), smoothstep(0.0, 0.35, ch)), vec3(1.0, 0.92, 0.66), smoothstep(0.35, 0.9, ch)) * (0.7 + 0.9 * ch); feu = clamp(ch * 1.4, 0.0, 1.0);
  } else if (sorte < 1.5) {                                                  // 1 fumée : éclairée par le ciel et le soleil
    float b = nuage(q), m = clamp(1.0 - d - (1.0 - b) * 0.75, 0.0, 1.0); a = smoothstep(0.0, 0.4, m) * v_color0.w; vec3 r = normalize(vec3(v_uv, sqrt(max(0.05, 1.0 - d * d)))); c *= (u_ciel.xyz * 0.9 + u_couleurSoleil.xyz * (0.35 + 0.35 * r.y)) * (0.75 + 0.5 * b);
  } else if (sorte < 2.5) { a = pow(clamp(1.0 - abs(v_uv.y), 0.0, 1.0), 1.5) * clamp(1.0 - v_uv.x * v_uv.x, 0.0, 1.0) * v_color0.w; feu = 1.0; }                                        // 2 étincelle, traînée
  else if (sorte < 3.5) { float o = atan2(v_uv.y, v_uv.x), e = 0.45 + 0.35 * abs(sin(o * 2.5 + v_perso.z * 9.0)) + 0.2 * bruit(vec2(o * 3.0, v_perso.z * 50.0)); a = pow(clamp(1.0 - d / e, 0.0, 1.0), 0.8) * v_color0.w; c = mix(c, vec3(1.0, 0.97, 0.85), clamp(1.0 - d * 2.5, 0.0, 1.0)); feu = 1.0; }   // 3 flamme de bouche en étoile
  else if (sorte < 4.5) { a = smoothstep(0.72, 0.9, d) * (1.0 - smoothstep(0.9, 1.0, d)) * v_color0.w; feu = 0.3; }                                                                       // 4 onde
  else { float b = bruit(q * 2.0); a = step(d, 0.55 + 0.4 * b) * v_color0.w; c *= (u_ciel.xyz + u_couleurSoleil.xyz * 0.5) * (0.6 + 0.6 * b); }                                         // 5 motte, éclat
  if (a < 0.004) discard;
  if (u_mode.x > 0.5) { float th = feu > 0.05 ? 1.0 : mix(0.75, 0.15, age); gl_FragColor = vec4(vec3_splat(th) * a, a); return; }
  float br = 1.0 - exp(-length(v_monde - u_oeil.xyz) * u_params.z); c = mix(c, u_brouillard.xyz, br * (1.0 - feu)); gl_FragColor = vec4(c * a, a * (1.0 - feu * 0.85));
}
