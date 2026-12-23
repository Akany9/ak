// Peau : 20 os, l'arme et 20 phalanges, trois texels par matrice 3 × 4 ; i_data0.xy : première matrice du personnage.
SAMPLER2D(s_os, 0);
void perso(vec4 debut, vec4 os, vec4 poids, vec3 p, vec3 n, out vec3 monde, out vec3 normale) {
  ivec4 j = ivec4(os * 255.0 + 0.5) * 3 + int(debut.x + 0.5); int y = int(debut.y + 0.5);
  vec4 a = texelFetch(s_os, ivec2(j.x, y), 0) * poids.x, b = texelFetch(s_os, ivec2(j.x + 1, y), 0) * poids.x, c = texelFetch(s_os, ivec2(j.x + 2, y), 0) * poids.x;
  if (poids.y > 0.0) { a += texelFetch(s_os, ivec2(j.y, y), 0) * poids.y; b += texelFetch(s_os, ivec2(j.y + 1, y), 0) * poids.y; c += texelFetch(s_os, ivec2(j.y + 2, y), 0) * poids.y; }
  if (poids.z > 0.0) { a += texelFetch(s_os, ivec2(j.z, y), 0) * poids.z; b += texelFetch(s_os, ivec2(j.z + 1, y), 0) * poids.z; c += texelFetch(s_os, ivec2(j.z + 2, y), 0) * poids.z; }
  if (poids.w > 0.0) { a += texelFetch(s_os, ivec2(j.w, y), 0) * poids.w; b += texelFetch(s_os, ivec2(j.w + 1, y), 0) * poids.w; c += texelFetch(s_os, ivec2(j.w + 2, y), 0) * poids.w; }
  vec4 q = vec4(p, 1.0); monde = vec3(dot(a, q), dot(b, q), dot(c, q)); normale = normalize(vec3(dot(a.xyz, n), dot(b.xyz, n), dot(c.xyz, n)));
}
