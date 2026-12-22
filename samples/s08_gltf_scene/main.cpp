#include <imgui.h>
#include "application/gltf_viewer_application.h"

namespace {

using namespace spark;

class SceneApp final : public application::GltfViewerApplication
{
public:
    std::string GetName() override { return "Spark Sample: Sponza Forward PBR"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool OnInit() override
    {
        GetCamera().LookAt({1.12F, -1.08F, 2.85F}, {0.14F, -0.10F, 0.F});
        GetCamera().SetPerspective({math::radians(39.F), 0.1F, 100.F});
        return LoadGltf("glTF-Sample-Assets/Models/Sponza/glTF/Sponza.gltf").is_valid();
    }

    void OnUI() override
    {
        if(ImGui::Begin("My Panel"))
        {
            ImGui::Text("Hello Sponza");
        }
        ImGui::End();
    }
};

int SparkMain(int argc, char** argv)
{
    SceneApp app;
    return app.Run(argc, argv) ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
