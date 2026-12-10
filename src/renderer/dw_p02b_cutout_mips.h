#ifndef DW_P02B_CUTOUT_MIPS_H
#define DW_P02B_CUTOUT_MIPS_H
#include <cstring>
inline void R_P02ACutoutMip(unsigned char* data, int w, int h)
{
	const int ow = w > 1 ? w / 2 : 1, oh = h > 1 ? h / 2 : 1;
	const int nx = w > 1 ? 2 : 1, ny = h > 1 ? 2 : 1;
	for (int y = 0; y < oh; ++y)
		for (int x = 0; x < ow; ++x)
		{
			unsigned a = 0, rgb[3] = {};
			for (int j = 0; j < ny; ++j)
				for (int i = 0; i < nx; ++i)
				{
					const unsigned char* p = data + 4 * ((y * ny + j) * w + x * nx + i);
					a += p[3];
					for (int c = 0; c < 3; ++c) rgb[c] += p[c] * p[3];
				}
			unsigned char* out = data + 4 * (y * ow + x);
			for (int c = 0; c < 3; ++c) out[c] = a ? (unsigned char)((rgb[c] + a/2) / a) : 0;
			out[3] = (unsigned char)((a + nx*ny/2) / (nx*ny));
		}
}

// Approximate original GE128 coverage with bounded alpha scaling.
// Operates on an upload copy, never feeds corrected alpha into later mips.
inline void R_P02ACorrectCutoutCoverage(unsigned char* dst, const unsigned char* src, int count, double target)
{
	unsigned hist[256] = {};
	for (int i = 0; i < count; ++i) ++hist[src[4*i+3]];
	int best = 8;
	double bestError = 2.0;
	for (int scale = 4; scale <= 16; ++scale)
	{
		unsigned covered = 0;
		for (int a = 0; a < 256; ++a)
			if ((a * scale + 4) / 8 >= 128) covered += hist[a];
		double error = (double)covered / count - target;
		if (error < 0) error = -error;
		const int dist = scale > 8 ? scale - 8 : 8 - scale;
		const int bestDist = best > 8 ? best - 8 : 8 - best;
		if (error < bestError || (error == bestError && dist < bestDist)) { best = scale; bestError = error; }
	}
	memcpy(dst, src, count * 4);
	for (int i = 0; i < count; ++i)
	{
		int a = (src[4*i+3] * best + 4) / 8;
		dst[4*i+3] = (unsigned char)(a > 255 ? 255 : a);
	}
}

 // P02B.5C.1: one-ring periodic edge color padding, for isolated repeat POT
 // GE128 variants only. Alpha and every nonzero-alpha pixel are immutable.
 // Read only covered neighbors, so the result is deterministic in-place.
 inline unsigned R_P02BPadTransparentRGB(unsigned char* data, int w, int h)
 {
     unsigned changed = 0;
     for (int y = 0; y < h; ++y)
         for (int x = 0; x < w; ++x) {
             unsigned char* p = data + 4 * (y*w+x);
             if (p[3]) continue;
             unsigned sum[3] = {}, weight = 0;
             for (int dy = -1; dy <= 1; ++dy)
                 for (int dx = -1; dx <= 1; ++dx) {
                     if (!dx && !dy) continue;
                     const unsigned char* q = data + 4 * (((y+dy+h)%h)*w + ((x+dx+w)%w));
                     if (q[3] < 128) continue;
                     const unsigned a = q[3];
                     weight += a;
                     for (int c = 0; c < 3; ++c) sum[c] += q[c]*a;
                 }
             if (!weight) continue;
             bool different = false;
             for (int c = 0; c < 3; ++c) {
                 const unsigned char v = (unsigned char)((sum[c]+weight/2)/weight);
                 different |= p[c] != v;
                 p[c] = v;
             }
             if (different) ++changed;
         }
     return changed;
 }

#endif
