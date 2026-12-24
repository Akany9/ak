$input v_texcoord0
// Image finale avant l'optique : réfractions, flou de mouvement (caméra, et chaque engin selon sa propre vitesse), halo, épaule au-dessus du blanc.
#include <bgfx_shader.sh>
SAMPLER2D(s_scene, 0); SAMPLER2D(s_onde, 1); SAMPLER2D(s_halo, 2);
uniform vec4 u_oeil, u_image[4], u_mobile[120]; uniform mat4 u_rayons, u_vpPrec;
// u_image : 0 part du trajet d'une image que voit l'obturateur (0 : pas de flou), force du halo, réfractions actives, temps ; 1 : dt, en deçà de cette distance rien ne bouge (mains, arme), nombre d'engins, sens de l'axe y ; 2 : décalage d'origine x z depuis l'image d'avant
// u_mobile, six par engin ou débris : trois lignes monde → boîte unité ; vitesse ramenée à l'origine ; rotation ; w des deux : trajet à l'écran pendant l'image ; place à l'écran, rayon (hauteurs d'image), distance
vec4 lit(vec2 uv) { return min(texture2DLod(s_scene, clamp(uv, 0.0005, 0.9995), 0.0), vec4_splat(60.0)); }
void main() {
  vec2 uv = v_texcoord0; if (u_image[0].z > 0.5) { vec2 o = texture2DLod(s_onde, uv, 0.0).xy; float n = length(o); vec2 b = min(uv, 1.0 - uv); uv += o * (0.022 / (0.022 + n)) * 0.8 * smoothstep(0.0, 0.05, min(b.x, b.y)); }
  vec4 s = lit(uv); vec3 c = min(s.xyz, vec3_splat(60.0)); float d = s.w > 1e-5 ? 1.0 / s.w : 4000.0;
  if (u_image[0].x > 0.0 && d > u_image[1].y) {
    vec4 l = mul(u_rayons, vec4(uv.x * 2.0 - 1.0, (uv.y * 2.0 - 1.0) * u_image[1].w, 1.0, 1.0)); vec3 p = u_oeil.xyz + normalize(l.xyz / l.w - u_oeil.xyz) * d, avant = p;
    float file = -1.0; vec2 trait = vec2_splat(0.0); float ratio = u_viewRect.z / u_viewRect.w;
    for (int i = 0; i < 20; ++i) { if (float(i) >= u_image[1].z) break; vec4 h = vec4(p, 1.0); vec3 b = abs(vec3(dot(u_mobile[i * 6], h), dot(u_mobile[i * 6 + 1], h), dot(u_mobile[i * 6 + 2], h))); vec4 w = u_mobile[i * 6 + 4], v = u_mobile[i * 6 + 3], e = u_mobile[i * 6 + 5]; if (max(b.x, max(b.y, b.z)) < 1.0) { avant = p - (v.xyz + cross(w.xyz, p)) * u_image[1].x; file = -1.0; break; }
      if (file < 0.0 && e.z > 0.0 && d > e.w) { vec2 m = vec2(v.w, w.w) * u_image[0].x, a = uv - e.xy; m.x *= ratio; a.x *= ratio; float l = dot(m, m); vec2 r = a - m * clamp(dot(a, m) / max(l, 1e-9), -0.5, 0.5); if (l > 1e-6 && dot(r, r) < e.z * e.z) { file = e.w; trait = vec2(v.w, w.w); } } }   // le fond juste à côté d'un débris rapide : le débris bave dessus
    vec4 q = mul(u_vpPrec, vec4(avant + vec3(u_image[2].x, 0.0, u_image[2].y), 1.0));
    if (q.w > 0.05) { vec2 a = vec2(q.x, q.y * u_image[1].w) / q.w * 0.5 + 0.5, v = (uv - a) * u_image[0].x; float n = length(v), j = fract(52.9829 * fract(dot(gl_FragCoord.xy, vec2(0.06711, 0.00584)))); 
      if (n > 0.0008) { v *= min(1.0, 0.045 / n); float t = 1.0; for (int i = 0; i < 8; ++i) { vec4 e = lit(uv + v * ((float(i) + j) / 8.0 - 0.5)); float de = e.w > 1e-5 ? 1.0 / e.w : 4000.0, k = de > d * 0.8 ? 1.0 : 0.0; c += e.xyz * k; t += k; } c /= t; }   // un objet plus proche ne bave pas sur le fond
      if (file > 0.0) { trait *= u_image[0].x; trait *= min(1.0, 0.045 / max(length(trait), 1e-5)); vec4 t = vec4_splat(0.0); for (int i = 0; i < 10; ++i) { vec4 e = lit(uv + trait * ((float(i) + j) / 10.0 - 0.5)); float de = e.w > 1e-5 ? 1.0 / e.w : 4000.0, k = de < min(file * 1.25 + 0.5, d * 0.92) ? 1.0 : 0.0; t += vec4(e.xyz * k, k); } c = (c * (10.0 - t.w) + t.xyz) / 10.0; } }
  }
  c += texture2DLod(s_halo, uv, 0.0).xyz * u_image[0].y; float m = max(c.x, max(c.y, c.z)), ex = max(m - 0.80, 0.0); if (ex > 0.0) { c *= (0.80 + 0.20 * (1.0 - exp(-ex / 0.45))) / m; c = mix(c, vec3_splat(max(c.x, max(c.y, c.z))), 0.75 * (1.0 - exp(-ex / 3.5))); }   // une flamme vive reste orangée et ne blanchit qu'au cœur
  gl_FragColor = vec4(c, 1.0);
}
