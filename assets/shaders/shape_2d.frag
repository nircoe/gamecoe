in vec2 localPos;
flat in vec4 color;
flat in uint shape;
out vec4 FragColor;

const uint CIRCLE = 4u;
const float RADIUS = 0.5;

void main()
{
    float dist = length(localPos);
    float edgeWidth = max(fwidth(dist), 1e-6);
    float alpha = 1.0;

    if (shape == CIRCLE)
    {
        alpha = 1.0 - smoothstep(RADIUS - edgeWidth, RADIUS, dist);
        if (alpha <= 0.0) discard;
    }

    FragColor = vec4(color.rgb, color.a * alpha);
}
