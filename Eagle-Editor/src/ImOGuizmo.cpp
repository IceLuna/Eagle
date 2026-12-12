#include "ImOGuizmo.h"

#include <imoguizmo/imoguizmo.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace Eagle::ImOGuizmo
{
	bool Render(float x, float y, float size, float* viewMatrix, float* projMatrix, float pivotDistance)
	{
		// ImOGuizmo scales its axes by the projection's [0][0] and [1][1], which are 1 / tan(FOV / 2) (with aspect ratio) for a perspective one,
		// so the guizmo grows with a narrow FOV and shrinks with a wide one (or depends on the view size, for an orthographic one).
		// It only shows the camera's orientation, so its scale is fixed to the one of the default camera FOV, keeping the aspect ratio
		constexpr float defaultFOV = 45.f;
		static const float defaultScale = 1.f / glm::tan(glm::radians(defaultFOV) * 0.5f);

		glm::mat4 projection = glm::make_mat4(projMatrix);
		const float scale = defaultScale / glm::abs(projection[1][1]);
		projection[0][0] *= scale;
		projection[1][1] *= scale;

		::ImOGuizmo::SetRect(x, y, size);
		return ::ImOGuizmo::DrawGizmo(viewMatrix, glm::value_ptr(projection), pivotDistance);
	}
}
