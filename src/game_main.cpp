#include <filagine/engine_runtime.hpp>

#include <cstdio>

int main(int, char **) {
	std::printf("running game runtime (no editor ui)\n");

	filagine::EngineRuntime::RuntimeOptions options;
	options.windowTitle = "filagine";

	return filagine::EngineRuntime().run(options);
}
