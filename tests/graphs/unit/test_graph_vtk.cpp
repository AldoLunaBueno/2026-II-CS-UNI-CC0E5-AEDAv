/**
 * @file test_graph_vtk.cpp
 * @brief Pruebas unitarias de GraphLayout en consola y renderizado offscreen 3D con VTK 9.
 */

#include "../../../src/containers/graphs/astar.h"
#include "../../../src/containers/graphs/graph.h"
#include "../../../src/utilities/clipped_graph_renderer.h"
#include "../../../src/utilities/layouts.h"
#include "../../../src/utilities/vtk_graph_viewer.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

void verifyPngFile(const std::string& path) {
	assert(std::filesystem::exists(path));
	assert(std::filesystem::file_size(path) > 1024);
	std::ifstream ifs(path, std::ios::binary);
	unsigned char sig[8] = {};
	ifs.read(reinterpret_cast<char*>(sig), 8);
	assert(ifs.good());
	const unsigned char pngMagic[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
	for (int i = 0; i < 8; ++i) {
		assert(sig[i] == pngMagic[i]);
	}
}

} // namespace

int main() {
	std::filesystem::create_directories("tmp");

	DirectedGraph<std::string, double> dg;
	dg.addVertex("A", {0.0, 0.0, 0.0}, 1);
	dg.addVertex("B", {4.0, 2.0, 1.5}, 2);
	dg.addVertex("C", {4.0, -2.0, -1.0}, 3);
	dg.addVertex("D", {8.0, 0.0, 2.0}, 4);
	dg.addEdge("A", "B", 4.8);
	dg.addEdge("A", "C", 5.0);
	dg.addEdge("B", "D", 4.6);
	dg.addEdge("C", "D", 5.2);

	auto res = astar_bidirectional_parallel(dg, std::string("A"), std::string("D"));
	assert(res.found);

	// 1. Verificar GraphLayout + ConsoleGraphRenderer y ClippedGraphRenderer
	GraphLayout layout(true, 48, 12);
	layout.highlightAStar(res);
	std::ostringstream ossConsole, ossClip;
	dg.draw(layout, ConsoleGraphRenderer(ossConsole));
	dg.draw(layout, ClippedGraphRenderer(ossClip, 40, 8));
	assert(!ossConsole.str().empty());
	assert(!ossClip.str().empty());

	// 2. Verificar VtkGraphViewer::renderToPng en grafo dirigido 3D con ruta A*
	const std::string pngDirected = "tmp/test_graph_vtk_directed.png";
	std::filesystem::remove(pngDirected);
	VtkGraphOptions opts;
	opts.width = 640;
	opts.height = 480;
	assert(VtkGraphViewer::renderToPng(dg, pngDirected, &res, opts));
	verifyPngFile(pngDirected);

	// 3. Verificar layout 3D force-directed automático cuando no hay coordenadas + VtkGraphRenderer
	UndirectedGraph<TX, double> ug;
	for (TX i = 1; i <= 6; ++i) ug.addVertex(i);
	ug.addEdge(1, 2, 1.0);
	ug.addEdge(2, 3, 2.0);
	ug.addEdge(3, 4, 1.5);
	ug.addEdge(4, 5, 2.5);
	ug.addEdge(5, 6, 1.0);
	ug.addEdge(6, 1, 3.0);

	const std::string pngUndirected = "tmp/test_graph_vtk_undirected.png";
	std::filesystem::remove(pngUndirected);
	assert(VtkGraphViewer::renderToPng(ug, pngUndirected, opts));
	verifyPngFile(pngUndirected);

	const std::string pngDrawable = "tmp/test_graph_vtk_drawable.png";
	std::filesystem::remove(pngDrawable);
	std::ostringstream vtkLog;
	ug.draw(GraphLayout{false}, VtkGraphRenderer(vtkLog, pngDrawable, opts));
	verifyPngFile(pngDrawable);

	std::filesystem::remove(pngDirected);
	std::filesystem::remove(pngUndirected);
	std::filesystem::remove(pngDrawable);

	std::cout << "[PASS] test_graph_vtk\n";
	return 0;
}
