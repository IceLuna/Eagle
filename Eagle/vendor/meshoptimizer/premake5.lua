project "meshoptimizer"
    kind "Staticlib"
    language "C++"
    cppdialect "C++17"
    staticruntime "Off"

    targetdir("bin/" .. outputdir .. "/%{prj.name}")
    objdir("bin-int/" .. outputdir .. "/%{prj.name}")

    files
    {
        "src/**.h",
        "src/**.cpp",
    }

    filter "system:windows"
        systemversion "latest"

    filter { "system:windows", "configurations:Debug" }
        runtime "Debug"

    filter { "system:windows", "configurations:ReleaseWithDebug" }
        runtime "Release"
        optimize "Speed"

    filter { "system:windows", "configurations:Release" }
        runtime "Release"
        optimize "Speed"
