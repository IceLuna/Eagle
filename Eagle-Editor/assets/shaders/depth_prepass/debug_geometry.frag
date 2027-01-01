#define EG_INHERIT_GBUFFER_NORMALS // They don't write the GBuffer normals
#include "depth_prepass/common.h"

void main()
{
	OutputNormals();
}
