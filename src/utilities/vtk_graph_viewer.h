/**
 * @file vtk_graph_viewer.h
 * @ingroup visualization
 * @brief Visualizador 3D interactivo y exportador PNG offscreen para grafos y trazas A* con VTK 9 (OpenGL2).
 */

#ifndef __VTK_GRAPH_VIEWER_H__
#define __VTK_GRAPH_VIEWER_H__

#include <vtkAutoInit.h>
VTK_MODULE_INIT(vtkRenderingOpenGL2);
VTK_MODULE_INIT(vtkInteractionStyle);
VTK_MODULE_INIT(vtkRenderingFreeType);

#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkCallbackCommand.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkConeSource.h>
#include <vtkCornerAnnotation.h>
#include <vtkDoubleArray.h>
#include <vtkGlyph3D.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkLine.h>
#include <vtkNew.h>
#include <vtkPNGWriter.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkSphereSource.h>
#include <vtkTextProperty.h>
#include <vtkTubeFilter.h>
#include <vtkUnsignedCharArray.h>
#include <vtkWindowToImageFilter.h>

#include "../containers/graphs/astar.h"
#include "../containers/graphs/graph.h"
#include "layouts/visual_graph.h"
#include "render.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

/** @brief Opciones de apariencia e interacción del visor 3D VTK. */
struct VtkGraphOptions {
	int         width           = 1280;
	int         height          = 800;
	std::string windowTitle     = "AEDAv - Grafo 3D + A* (VTK 9)";
	double      sphereRadius    = 0.0;  /**< `0.0` = autoescalado según la envolvente 3D. */
	double      tubeRadius      = 0.0;  /**< `0.0` = autoescalado según la envolvente 3D. */
	bool        showLabels      = true;
	bool        showWeights     = true;
	bool        showVisited     = true;
	int         animationStepMs = 350;
	double      bgR             = 0.07;
	double      bgG             = 0.09;
	double      bgB             = 0.13;
	std::string screenshotPath  = "output/graph_vtk_capture.png";
};

namespace vtk_graph_detail {

enum class Role {
	Default,
	Visited,
	Frontier,
	Meeting,
	Path,
	Start,
	Goal
};

struct SnapshotNode {
	std::string keyStr;
	double      x = 0.0;
	double      y = 0.0;
	double      z = 0.0;
	Role        role = Role::Default;
};

struct SnapshotEdge {
	size_t      fromIdx = 0;
	size_t      toIdx   = 0;
	double      weight  = 1.0;
	std::string weightStr;
	bool        onPath  = false;
};

struct GraphSnapshot {
	bool                     directed = true;
	std::vector<SnapshotNode> nodes;
	std::vector<SnapshotEdge> edges;
	std::vector<size_t>       visitedIndices;
	std::vector<size_t>       pathIndices;
	std::string               hudStats;
};

template <typename T>
inline std::string toStr(const T& v) {
	std::ostringstream oss;
	oss << v;
	return oss.str();
}

inline std::string formatWeight(double w) {
	std::ostringstream oss;
	if (std::abs(w - std::round(w)) < 1e-6) {
		oss << static_cast<long long>(std::llround(w));
	} else {
		oss << std::fixed << std::setprecision(2) << w;
	}
	return oss.str();
}

inline void roleColor(Role r, bool showVisited, unsigned char rgb[3]) {
	switch (r) {
	case Role::Start:
		rgb[0] = 34; rgb[1] = 197; rgb[2] = 94; return;   // Verde esmeralda
	case Role::Goal:
		rgb[0] = 244; rgb[1] = 63; rgb[2] = 94; return;   // Carmesí
	case Role::Path:
		rgb[0] = 34; rgb[1] = 211; rgb[2] = 238; return;  // Cian brillante
	case Role::Meeting:
		rgb[0] = 232; rgb[1] = 121; rgb[2] = 249; return; // Magenta
	case Role::Visited:
		if (showVisited) {
			rgb[0] = 56; rgb[1] = 189; rgb[2] = 248; return; // Azul cielo
		}
		break;
	case Role::Frontier:
		if (showVisited) {
			rgb[0] = 251; rgb[1] = 191; rgb[2] = 36; return; // Ámbar
		}
		break;
	case Role::Default:
	default:
		break;
	}
	rgb[0] = 148; rgb[1] = 163; rgb[2] = 184; // Gris pizarra
}

inline void applyForceDirected3DIfNeeded(std::vector<SnapshotNode>& nodes,
                                         const std::vector<SnapshotEdge>& edges) {
	const size_t n = nodes.size();
	if (n <= 1) return;

	double minX = nodes[0].x, maxX = nodes[0].x;
	double minY = nodes[0].y, maxY = nodes[0].y;
	double minZ = nodes[0].z, maxZ = nodes[0].z;
	for (const auto& nd : nodes) {
		minX = std::min(minX, nd.x); maxX = std::max(maxX, nd.x);
		minY = std::min(minY, nd.y); maxY = std::max(maxY, nd.y);
		minZ = std::min(minZ, nd.z); maxZ = std::max(maxZ, nd.z);
	}
	if ((maxX - minX) > 1e-6 || (maxY - minY) > 1e-6 || (maxZ - minZ) > 1e-6) {
		return;
	}

	// Inicialización determinística en hélice 3D (esfera áurea)
	const double golden = M_PI * (3.0 - std::sqrt(5.0));
	const double radius = std::max(4.0, std::cbrt(static_cast<double>(n)) * 3.5);
	for (size_t i = 0; i < n; ++i) {
		const double yNorm = 1.0 - (2.0 * static_cast<double>(i) + 1.0) / static_cast<double>(n);
		const double rSlice = std::sqrt(std::max(0.0, 1.0 - yNorm * yNorm));
		const double theta = golden * static_cast<double>(i);
		nodes[i].x = radius * rSlice * std::cos(theta);
		nodes[i].y = radius * yNorm;
		nodes[i].z = radius * rSlice * std::sin(theta);
	}

	const double k = std::max(1.5, radius / std::cbrt(static_cast<double>(n)));
	double temp = radius * 0.35;
	std::vector<double> dx(n), dy(n), dz(n);

	for (int iter = 0; iter < 100; ++iter) {
		std::fill(dx.begin(), dx.end(), 0.0);
		std::fill(dy.begin(), dy.end(), 0.0);
		std::fill(dz.begin(), dz.end(), 0.0);

		for (size_t i = 0; i < n; ++i) {
			for (size_t j = i + 1; j < n; ++j) {
				const double vx = nodes[i].x - nodes[j].x;
				const double vy = nodes[i].y - nodes[j].y;
				const double vz = nodes[i].z - nodes[j].z;
				const double dist = std::max(1e-4, std::sqrt(vx * vx + vy * vy + vz * vz));
				const double force = (k * k) / dist;
				const double fx = (vx / dist) * force;
				const double fy = (vy / dist) * force;
				const double fz = (vz / dist) * force;
				dx[i] += fx; dy[i] += fy; dz[i] += fz;
				dx[j] -= fx; dy[j] -= fy; dz[j] -= fz;
			}
		}

		for (const auto& e : edges) {
			if (e.fromIdx == e.toIdx) continue;
			const double vx = nodes[e.fromIdx].x - nodes[e.toIdx].x;
			const double vy = nodes[e.fromIdx].y - nodes[e.toIdx].y;
			const double vz = nodes[e.fromIdx].z - nodes[e.toIdx].z;
			const double dist = std::max(1e-4, std::sqrt(vx * vx + vy * vy + vz * vz));
			const double force = (dist * dist) / k;
			const double fx = (vx / dist) * force;
			const double fy = (vy / dist) * force;
			const double fz = (vz / dist) * force;
			dx[e.fromIdx] -= fx; dy[e.fromIdx] -= fy; dz[e.fromIdx] -= fz;
			dx[e.toIdx]   += fx; dy[e.toIdx]   += fy; dz[e.toIdx]   += fz;
		}

		for (size_t i = 0; i < n; ++i) {
			const double d = std::max(1e-4, std::sqrt(dx[i] * dx[i] + dy[i] * dy[i] + dz[i] * dz[i]));
			const double step = std::min(d, temp);
			nodes[i].x += (dx[i] / d) * step;
			nodes[i].y += (dy[i] / d) * step;
			nodes[i].z += (dz[i] / d) * step;
		}
		temp *= 0.96;
	}
}

template <typename GraphT, typename AStarRes>
inline GraphSnapshot captureGraphSnapshot(const GraphT& graph, const AStarRes* astarRes) {
	GraphSnapshot snap;
	snap.directed = GraphT::Directed;

	std::unordered_map<std::string, size_t> keyToIdx;
	{
		std::shared_lock rw_lk(graph.rwMutex());
		for (const auto& item : graph) {
			const auto& v = item.getValue();
			std::string ks = toStr(v.getKey());
			keyToIdx[ks] = snap.nodes.size();
			snap.nodes.push_back(SnapshotNode{ks, v.getPos().x, v.getPos().y, v.getPos().z, Role::Default});
		}

		for (const auto& item : graph) {
			const auto& v = item.getValue();
			const size_t fromIdx = keyToIdx[toStr(v.getKey())];
			const auto& out = v.outEdges();
			for (size_t i = 0; i < out.size(); ++i) {
				const auto& e = out[i].getValue();
				const auto it = keyToIdx.find(toStr(e.getTo()));
				if (it == keyToIdx.end()) continue;
				const size_t toIdx = it->second;
				if (!snap.directed && fromIdx > toIdx) continue;
				const double w = static_cast<double>(e.getWeight());
				snap.edges.push_back(SnapshotEdge{fromIdx, toIdx, w, formatWeight(w), false});
			}
		}
	}

	if (astarRes) {
		for (size_t i = 0; i < astarRes->openFrontier.size(); ++i) {
			if (auto it = keyToIdx.find(toStr(astarRes->openFrontier[i].getValue())); it != keyToIdx.end()) {
				snap.nodes[it->second].role = Role::Frontier;
			}
		}
		for (size_t i = 0; i < astarRes->visitedOrder.size(); ++i) {
			if (auto it = keyToIdx.find(toStr(astarRes->visitedOrder[i].getValue())); it != keyToIdx.end()) {
				snap.visitedIndices.push_back(it->second);
				snap.nodes[it->second].role = Role::Visited;
			}
		}
		for (size_t i = 0; i < astarRes->path.size(); ++i) {
			if (auto it = keyToIdx.find(toStr(astarRes->path[i].getValue())); it != keyToIdx.end()) {
				snap.pathIndices.push_back(it->second);
				snap.nodes[it->second].role = Role::Path;
			}
		}
		if (astarRes->meetingVertex.has_value()) {
			if (auto it = keyToIdx.find(toStr(*astarRes->meetingVertex)); it != keyToIdx.end()) {
				snap.nodes[it->second].role = Role::Meeting;
			}
		}
		if (!snap.pathIndices.empty()) {
			snap.nodes[snap.pathIndices.front()].role = Role::Start;
			snap.nodes[snap.pathIndices.back()].role  = Role::Goal;
		}

		// Marcar aristas pertenecientes a la ruta óptima
		for (size_t i = 0; i + 1 < snap.pathIndices.size(); ++i) {
			const size_t u = snap.pathIndices[i];
			const size_t v = snap.pathIndices[i + 1];
			for (auto& edge : snap.edges) {
				if ((edge.fromIdx == u && edge.toIdx == v) ||
				    (!snap.directed && edge.fromIdx == v && edge.toIdx == u)) {
					edge.onPath = true;
				}
			}
		}
	}

	applyForceDirected3DIfNeeded(snap.nodes, snap.edges);

	std::ostringstream hud;
	hud << (snap.directed ? "Grafo Dirigido" : "Grafo No Dirigido")
	    << " | |V|=" << snap.nodes.size()
	    << " | |E|=" << snap.edges.size();
	if (astarRes) {
		hud << "\nA*: ";
		if (astarRes->found) {
			hud << "Costo=" << formatWeight(static_cast<double>(astarRes->totalCost))
			    << " | Ruta=" << astarRes->path.size() << " nodos";
		} else {
			hud << "Sin ruta";
		}
		hud << " | Expandidos=" << astarRes->expandedNodes
		    << " | " << std::fixed << std::setprecision(1) << astarRes->elapsedMicroseconds << " us";
	}
	snap.hudStats = hud.str();
	return snap;
}

inline GraphSnapshot captureVisualGraphSnapshot(const VisualGraph& vg) {
	GraphSnapshot snap;
	snap.directed = vg.directed;

	std::unordered_map<TX, size_t> idToIdx;
	for (const auto& item : vg.nodes) {
		const VisualNode& vn = item.getValue();
		idToIdx[vn.id] = snap.nodes.size();
		snap.nodes.push_back(SnapshotNode{
			vn.label,
			static_cast<double>(vn.x),
			-static_cast<double>(vn.y) * 2.0,
			0.0,
			Role::Default
		});
	}

	for (const auto& item : vg.edges) {
		const VisualEdge& ve = item.getValue();
		const auto itFrom = idToIdx.find(ve.from_id);
		const auto itTo   = idToIdx.find(ve.to_id);
		if (itFrom == idToIdx.end() || itTo == idToIdx.end()) continue;
		snap.edges.push_back(SnapshotEdge{itFrom->second, itTo->second, 1.0, "", false});
	}

	std::ostringstream hud;
	hud << (snap.directed ? "VisualGraph Dirigido" : "VisualGraph No Dirigido")
	    << " | Nodos=" << snap.nodes.size()
	    << " | Aristas=" << snap.edges.size();
	snap.hudStats = hud.str();
	return snap;
}

struct InteractiveContext {
	GraphSnapshot                          snap;
	VtkGraphOptions                        opts;
	double                                 sphereRadius = 0.25;
	vtkSmartPointer<vtkUnsignedCharArray>  nodeColors;
	vtkSmartPointer<vtkPolyData>           nodePolyData;
	vtkSmartPointer<vtkPolyData>           animPointsPoly;
	vtkSmartPointer<vtkActor>              animActor;
	std::vector<vtkSmartPointer<vtkBillboardTextActor3D>> labelActors;
	vtkSmartPointer<vtkRenderer>           renderer;
	vtkSmartPointer<vtkRenderWindow>       renderWindow;
	vtkSmartPointer<vtkRenderWindowInteractor> interactor;
	bool                                   labelsVisible  = true;
	bool                                   visitedVisible = true;
	bool                                   animating      = false;
	size_t                                 animStep       = 0;
	int                                    timerId        = -1;
};

inline void refreshNodeColors(InteractiveContext& ctx) {
	if (!ctx.nodeColors || !ctx.nodePolyData) return;
	for (vtkIdType i = 0; i < static_cast<vtkIdType>(ctx.snap.nodes.size()); ++i) {
		unsigned char rgb[3];
		roleColor(ctx.snap.nodes[static_cast<size_t>(i)].role, ctx.visitedVisible, rgb);
		ctx.nodeColors->SetTypedTuple(i, rgb);
	}
	ctx.nodeColors->Modified();
	ctx.nodePolyData->Modified();
}

inline void updateAnimationStep(InteractiveContext& ctx) {
	if (!ctx.animPointsPoly || !ctx.animActor) return;
	vtkNew<vtkPoints> pts;
	const size_t limit = std::min(ctx.animStep, ctx.snap.visitedIndices.size());
	for (size_t i = 0; i < limit; ++i) {
		const auto& nd = ctx.snap.nodes[ctx.snap.visitedIndices[i]];
		pts->InsertNextPoint(nd.x, nd.y, nd.z);
	}
	ctx.animPointsPoly->SetPoints(pts);
	ctx.animPointsPoly->Modified();
	ctx.animActor->SetVisibility(limit > 0 ? 1 : 0);
}

inline void saveScreenshot(vtkRenderWindow* rw, const std::string& path) {
	if (!rw || path.empty()) return;
	std::filesystem::path p(path);
	if (p.has_parent_path()) {
		std::error_code ec;
		std::filesystem::create_directories(p.parent_path(), ec);
	}
	rw->Render();
	vtkNew<vtkWindowToImageFilter> w2i;
	w2i->SetInput(rw);
	w2i->SetInputBufferTypeToRGB();
	w2i->ReadFrontBufferOff();
	w2i->Update();

	vtkNew<vtkPNGWriter> writer;
	writer->SetFileName(path.c_str());
	writer->SetInputConnection(w2i->GetOutputPort());
	writer->Write();
}

inline void onKeyPressOrTimer(vtkObject*, unsigned long eventId, void* clientData, void*) {
	auto* ctx = static_cast<InteractiveContext*>(clientData);
	if (!ctx) return;

	if (eventId == vtkCommand::TimerEvent) {
		if (!ctx->animating) return;
		if (ctx->animStep < ctx->snap.visitedIndices.size()) {
			++ctx->animStep;
			updateAnimationStep(*ctx);
			ctx->renderWindow->Render();
		} else {
			ctx->animating = false;
			if (ctx->timerId >= 0) {
				ctx->interactor->DestroyTimer(ctx->timerId);
				ctx->timerId = -1;
			}
		}
		return;
	}

	if (eventId == vtkCommand::KeyPressEvent && ctx->interactor) {
		std::string key = ctx->interactor->GetKeySym() ? ctx->interactor->GetKeySym() : "";
		if (key == "space") {
			if (ctx->snap.visitedIndices.empty()) return;
			if (ctx->timerId >= 0) {
				ctx->interactor->DestroyTimer(ctx->timerId);
				ctx->timerId = -1;
			}
			ctx->animStep  = 0;
			ctx->animating = true;
			updateAnimationStep(*ctx);
			ctx->timerId = ctx->interactor->CreateRepeatingTimer(std::max(60, ctx->opts.animationStepMs));
			ctx->renderWindow->Render();
		} else if (key == "l" || key == "L") {
			ctx->labelsVisible = !ctx->labelsVisible;
			for (auto& actor : ctx->labelActors) {
				actor->SetVisibility(ctx->labelsVisible ? 1 : 0);
			}
			ctx->renderWindow->Render();
		} else if (key == "v" || key == "V") {
			ctx->visitedVisible = !ctx->visitedVisible;
			refreshNodeColors(*ctx);
			ctx->renderWindow->Render();
		} else if (key == "r" || key == "R") {
			ctx->renderer->ResetCamera();
			ctx->renderWindow->Render();
		} else if (key == "s" || key == "S") {
			saveScreenshot(ctx->renderWindow, ctx->opts.screenshotPath);
			std::cout << "[VTK] Captura guardada en: " << ctx->opts.screenshotPath << std::endl;
		} else if (key == "q" || key == "Q" || key == "Escape") {
			ctx->interactor->ExitCallback();
		}
	}
}

inline void buildScene(InteractiveContext& ctx) {
	const auto& snap = ctx.snap;
	const auto& opts = ctx.opts;

	ctx.renderer = vtkSmartPointer<vtkRenderer>::New();
	ctx.renderer->SetBackground(opts.bgR, opts.bgG, opts.bgB);

	// Calcular envolvente 3D para autoescala de esferas, tubos y conos
	double diag = 10.0;
	if (!snap.nodes.empty()) {
		double minX = snap.nodes[0].x, maxX = snap.nodes[0].x;
		double minY = snap.nodes[0].y, maxY = snap.nodes[0].y;
		double minZ = snap.nodes[0].z, maxZ = snap.nodes[0].z;
		for (const auto& nd : snap.nodes) {
			minX = std::min(minX, nd.x); maxX = std::max(maxX, nd.x);
			minY = std::min(minY, nd.y); maxY = std::max(maxY, nd.y);
			minZ = std::min(minZ, nd.z); maxZ = std::max(maxZ, nd.z);
		}
		const double dx = maxX - minX, dy = maxY - minY, dz = maxZ - minZ;
		diag = std::max(2.0, std::sqrt(dx * dx + dy * dy + dz * dz));
	}

	const double sphereR = (opts.sphereRadius > 0.0) ? opts.sphereRadius : (diag * 0.028);
	const double tubeR   = (opts.tubeRadius > 0.0) ? opts.tubeRadius : (diag * 0.0065);
	ctx.sphereRadius     = sphereR;

	// 1. Nodos (esferas 3D coloreadas por rol semántico)
	if (!snap.nodes.empty()) {
		vtkNew<vtkPoints> points;
		ctx.nodeColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
		ctx.nodeColors->SetNumberOfComponents(3);
		ctx.nodeColors->SetName("Colors");

		for (const auto& nd : snap.nodes) {
			points->InsertNextPoint(nd.x, nd.y, nd.z);
			unsigned char rgb[3];
			roleColor(nd.role, ctx.visitedVisible, rgb);
			ctx.nodeColors->InsertNextTuple3(rgb[0], rgb[1], rgb[2]);
		}

		ctx.nodePolyData = vtkSmartPointer<vtkPolyData>::New();
		ctx.nodePolyData->SetPoints(points);
		ctx.nodePolyData->GetPointData()->SetScalars(ctx.nodeColors);

		vtkNew<vtkSphereSource> sphere;
		sphere->SetRadius(sphereR);
		sphere->SetThetaResolution(20);
		sphere->SetPhiResolution(20);

		vtkNew<vtkGlyph3D> glyph;
		glyph->SetSourceConnection(sphere->GetOutputPort());
		glyph->SetInputData(ctx.nodePolyData);
		glyph->SetScaleModeToDataScalingOff();
		glyph->SetColorModeToColorByScalar();

		vtkNew<vtkPolyDataMapper> mapper;
		mapper->SetInputConnection(glyph->GetOutputPort());
		mapper->ScalarVisibilityOn();
		mapper->SetScalarModeToUsePointData();

		vtkNew<vtkActor> actor;
		actor->SetMapper(mapper);
		actor->GetProperty()->SetSpecular(0.35);
		actor->GetProperty()->SetSpecularPower(25.0);
		ctx.renderer->AddActor(actor);
	}

	// 2. Aristas base y ruta óptima A*
	if (!snap.edges.empty()) {
		vtkNew<vtkPoints>    allPts;
		vtkNew<vtkCellArray> baseLines;
		vtkNew<vtkCellArray> pathLines;

		for (const auto& nd : snap.nodes) {
			allPts->InsertNextPoint(nd.x, nd.y, nd.z);
		}

		bool hasBase = false, hasPath = false;
		for (const auto& e : snap.edges) {
			if (e.fromIdx == e.toIdx) continue;
			vtkNew<vtkLine> line;
			line->GetPointIds()->SetId(0, static_cast<vtkIdType>(e.fromIdx));
			line->GetPointIds()->SetId(1, static_cast<vtkIdType>(e.toIdx));
			if (e.onPath) {
				pathLines->InsertNextCell(line);
				hasPath = true;
			} else {
				baseLines->InsertNextCell(line);
				hasBase = true;
			}
		}

		if (hasBase) {
			vtkNew<vtkPolyData> basePoly;
			basePoly->SetPoints(allPts);
			basePoly->SetLines(baseLines);

			vtkNew<vtkTubeFilter> tube;
			tube->SetInputData(basePoly);
			tube->SetRadius(tubeR);
			tube->SetNumberOfSides(10);
			tube->CappingOn();

			vtkNew<vtkPolyDataMapper> mapper;
			mapper->SetInputConnection(tube->GetOutputPort());
			mapper->ScalarVisibilityOff();

			vtkNew<vtkActor> actor;
			actor->SetMapper(mapper);
			actor->GetProperty()->SetColor(0.55, 0.62, 0.72);
			actor->GetProperty()->SetOpacity(0.45);
			ctx.renderer->AddActor(actor);
		}

		if (hasPath) {
			vtkNew<vtkPolyData> pathPoly;
			pathPoly->SetPoints(allPts);
			pathPoly->SetLines(pathLines);

			vtkNew<vtkTubeFilter> tube;
			tube->SetInputData(pathPoly);
			tube->SetRadius(tubeR * 2.1);
			tube->SetNumberOfSides(14);
			tube->CappingOn();

			vtkNew<vtkPolyDataMapper> mapper;
			mapper->SetInputConnection(tube->GetOutputPort());
			mapper->ScalarVisibilityOff();

			vtkNew<vtkActor> actor;
			actor->SetMapper(mapper);
			actor->GetProperty()->SetColor(0.13, 0.92, 0.88);
			actor->GetProperty()->SetAmbient(0.35);
			actor->GetProperty()->SetSpecular(0.5);
			ctx.renderer->AddActor(actor);
		}

		// Conos direccionales para grafos dirigidos
		if (snap.directed) {
			vtkNew<vtkPoints>            conePts;
			vtkNew<vtkDoubleArray>       coneDirs;
			vtkNew<vtkUnsignedCharArray> coneColors;
			coneDirs->SetNumberOfComponents(3);
			coneColors->SetNumberOfComponents(3);
			coneColors->SetName("Colors");

			for (const auto& e : snap.edges) {
				if (e.fromIdx == e.toIdx) continue;
				const auto& a = snap.nodes[e.fromIdx];
				const auto& b = snap.nodes[e.toIdx];
				const double vx = b.x - a.x, vy = b.y - a.y, vz = b.z - a.z;
				const double len = std::sqrt(vx * vx + vy * vy + vz * vz);
				if (len < 1e-6) continue;
				const double t = std::max(0.55, 1.0 - (sphereR * 1.65) / len);
				conePts->InsertNextPoint(a.x + t * vx, a.y + t * vy, a.z + t * vz);
				coneDirs->InsertNextTuple3(vx / len, vy / len, vz / len);
				if (e.onPath) {
					coneColors->InsertNextTuple3(34, 235, 224);
				} else {
					coneColors->InsertNextTuple3(160, 174, 192);
				}
			}

			if (conePts->GetNumberOfPoints() > 0) {
				vtkNew<vtkPolyData> conePoly;
				conePoly->SetPoints(conePts);
				conePoly->GetPointData()->SetVectors(coneDirs);
				conePoly->GetPointData()->SetScalars(coneColors);

				vtkNew<vtkConeSource> cone;
				cone->SetHeight(sphereR * 1.15);
				cone->SetRadius(sphereR * 0.42);
				cone->SetResolution(12);

				vtkNew<vtkGlyph3D> glyph;
				glyph->SetSourceConnection(cone->GetOutputPort());
				glyph->SetInputData(conePoly);
				glyph->OrientOn();
				glyph->SetVectorModeToUseVector();
				glyph->SetScaleModeToDataScalingOff();
				glyph->SetColorModeToColorByScalar();

				vtkNew<vtkPolyDataMapper> mapper;
				mapper->SetInputConnection(glyph->GetOutputPort());
				mapper->ScalarVisibilityOn();
				mapper->SetScalarModeToUsePointData();

				vtkNew<vtkActor> actor;
				actor->SetMapper(mapper);
				ctx.renderer->AddActor(actor);
			}
		}
	}

	// 3. Halo dinámico para animación paso a paso de la exploración A*
	{
		ctx.animPointsPoly = vtkSmartPointer<vtkPolyData>::New();
		vtkNew<vtkPoints> emptyPts;
		ctx.animPointsPoly->SetPoints(emptyPts);

		vtkNew<vtkSphereSource> haloSphere;
		haloSphere->SetRadius(sphereR * 1.38);
		haloSphere->SetThetaResolution(16);
		haloSphere->SetPhiResolution(16);

		vtkNew<vtkGlyph3D> haloGlyph;
		haloGlyph->SetSourceConnection(haloSphere->GetOutputPort());
		haloGlyph->SetInputData(ctx.animPointsPoly);
		haloGlyph->SetScaleModeToDataScalingOff();

		vtkNew<vtkPolyDataMapper> haloMapper;
		haloMapper->SetInputConnection(haloGlyph->GetOutputPort());
		haloMapper->ScalarVisibilityOff();

		ctx.animActor = vtkSmartPointer<vtkActor>::New();
		ctx.animActor->SetMapper(haloMapper);
		ctx.animActor->GetProperty()->SetColor(1.0, 0.72, 0.12);
		ctx.animActor->GetProperty()->SetOpacity(0.50);
		ctx.animActor->SetVisibility(0);
		ctx.renderer->AddActor(ctx.animActor);
	}

	// 4. Etiquetas 3D Billboard para vértices y pesos
	ctx.labelsVisible = opts.showLabels;
	if (snap.nodes.size() <= 80) {
		for (const auto& nd : snap.nodes) {
			vtkNew<vtkBillboardTextActor3D> txt;
			txt->SetInput(nd.keyStr.c_str());
			txt->SetPosition(nd.x, nd.y + sphereR * 1.65, nd.z);
			txt->SetDisplayOffset(0, 10);
			txt->GetTextProperty()->SetFontSize(14);
			txt->GetTextProperty()->SetBold(1);
			txt->GetTextProperty()->SetShadow(1);
			txt->GetTextProperty()->SetColor(0.95, 0.97, 1.0);
			txt->SetVisibility(ctx.labelsVisible ? 1 : 0);
			ctx.renderer->AddActor(txt);
			ctx.labelActors.push_back(txt);
		}
	}

	if (opts.showWeights && snap.edges.size() <= 60) {
		std::unordered_map<std::string, bool> placedWeightPairs;
		for (const auto& e : snap.edges) {
			if (e.fromIdx == e.toIdx || e.weightStr.empty()) continue;
			const size_t lo = std::min(e.fromIdx, e.toIdx);
			const size_t hi = std::max(e.fromIdx, e.toIdx);
			const std::string pairKey = std::to_string(lo) + ":" + std::to_string(hi) + ":" + e.weightStr;
			if (!placedWeightPairs.emplace(pairKey, true).second) continue;

			const auto& a = snap.nodes[e.fromIdx];
			const auto& b = snap.nodes[e.toIdx];
			vtkNew<vtkBillboardTextActor3D> wtxt;
			wtxt->SetInput(e.weightStr.c_str());
			wtxt->SetPosition((a.x + b.x) * 0.5, (a.y + b.y) * 0.5 + sphereR * 0.45, (a.z + b.z) * 0.5);
			wtxt->GetTextProperty()->SetFontSize(11);
			wtxt->GetTextProperty()->SetShadow(1);
			if (e.onPath) {
				wtxt->GetTextProperty()->SetColor(0.25, 0.98, 0.92);
				wtxt->GetTextProperty()->SetBold(1);
			} else {
				wtxt->GetTextProperty()->SetColor(0.75, 0.80, 0.88);
			}
			wtxt->SetVisibility(ctx.labelsVisible ? 1 : 0);
			ctx.renderer->AddActor(wtxt);
			ctx.labelActors.push_back(wtxt);
		}
	}

	// 5. HUD de estadísticas y controles
	vtkNew<vtkCornerAnnotation> corner;
	corner->SetLinearFontScaleFactor(2);
	corner->SetNonlinearFontScaleFactor(1);
	corner->SetMaximumFontSize(15);
	corner->SetText(2, snap.hudStats.c_str());
	corner->SetText(0, "[Space] Animar A* | [L] Etiquetas | [V] Visitados | [R] Centrar | [S] PNG | [Q] Salir");
	corner->GetTextProperty()->SetColor(0.90, 0.94, 0.98);
	ctx.renderer->AddViewProp(corner);

	ctx.renderer->ResetCamera();
	if (auto* cam = ctx.renderer->GetActiveCamera()) {
		cam->Elevation(18.0);
		cam->Azimuth(24.0);
		ctx.renderer->ResetCameraClippingRange();
	}
}

} // namespace vtk_graph_detail

/**
 * @class VtkGraphViewer
 * @brief Visor 3D interactivo y exportador PNG offscreen basado en VTK 9 (`vtkRenderingOpenGL2`).
 */
class VtkGraphViewer {
public:
	/** @brief Abre una ventana 3D interactiva de VTK mostrando el grafo (sin traza A*). */
	template <typename GraphT>
	static void showInteractive(const GraphT& graph, const VtkGraphOptions& opts = {}) {
		showInteractive(graph, static_cast<const AStarResult<typename GraphT::VertexKey, typename GraphT::Weight>*>(nullptr), opts);
	}

	/** @brief Abre una ventana 3D interactiva de VTK mostrando el grafo y opcionalmente la traza A*. */
	template <typename GraphT, typename AStarRes>
	static void showInteractive(const GraphT& graph,
	                            const AStarRes* astarRes,
	                            const VtkGraphOptions& opts = {}) {
		vtk_graph_detail::InteractiveContext ctx;
		ctx.opts           = opts;
		ctx.visitedVisible = opts.showVisited;
		ctx.snap           = vtk_graph_detail::captureGraphSnapshot(graph, astarRes);

		vtk_graph_detail::buildScene(ctx);

		ctx.renderWindow = vtkSmartPointer<vtkRenderWindow>::New();
		ctx.renderWindow->AddRenderer(ctx.renderer);
		ctx.renderWindow->SetSize(opts.width, opts.height);
		ctx.renderWindow->SetWindowName(opts.windowTitle.c_str());

		ctx.interactor = vtkSmartPointer<vtkRenderWindowInteractor>::New();
		vtkNew<vtkInteractorStyleTrackballCamera> style;
		ctx.interactor->SetInteractorStyle(style);
		ctx.interactor->SetRenderWindow(ctx.renderWindow);

		vtkNew<vtkCallbackCommand> cb;
		cb->SetClientData(&ctx);
		cb->SetCallback(vtk_graph_detail::onKeyPressOrTimer);
		ctx.interactor->AddObserver(vtkCommand::KeyPressEvent, cb);
		ctx.interactor->AddObserver(vtkCommand::TimerEvent, cb);

		ctx.renderWindow->Render();
		ctx.interactor->Initialize();
		ctx.interactor->Start();
	}

	/** @brief Renderiza la escena 3D en modo offscreen (sin traza A*) y la exporta como PNG. */
	template <typename GraphT>
	static bool renderToPng(const GraphT& graph,
	                        const std::string& pngPath,
	                        const VtkGraphOptions& opts = {}) {
		return renderToPng(graph, pngPath,
		                   static_cast<const AStarResult<typename GraphT::VertexKey, typename GraphT::Weight>*>(nullptr),
		                   opts);
	}

	/** @brief Renderiza la escena 3D en modo offscreen y la exporta como imagen PNG. */
	template <typename GraphT, typename AStarRes>
	static bool renderToPng(const GraphT& graph,
	                        const std::string& pngPath,
	                        const AStarRes* astarRes,
	                        const VtkGraphOptions& opts = {}) {
		vtk_graph_detail::InteractiveContext ctx;
		ctx.opts           = opts;
		ctx.visitedVisible = opts.showVisited;
		ctx.snap           = vtk_graph_detail::captureGraphSnapshot(graph, astarRes);

		vtk_graph_detail::buildScene(ctx);

		ctx.renderWindow = vtkSmartPointer<vtkRenderWindow>::New();
		ctx.renderWindow->SetOffScreenRendering(1);
		ctx.renderWindow->AddRenderer(ctx.renderer);
		ctx.renderWindow->SetSize(opts.width, opts.height);
		ctx.renderWindow->SetWindowName(opts.windowTitle.c_str());

		vtk_graph_detail::saveScreenshot(ctx.renderWindow, pngPath);
		return std::filesystem::exists(pngPath) && std::filesystem::file_size(pngPath) > 0;
	}

	/** @brief Renderiza un `VisualGraph` genérico hacia PNG offscreen o ventana interactiva. */
	static bool renderVisualGraph(const VisualGraph& vg,
	                              const std::string& pngPath = "",
	                              const VtkGraphOptions& opts = {}) {
		vtk_graph_detail::InteractiveContext ctx;
		ctx.opts           = opts;
		ctx.visitedVisible = opts.showVisited;
		ctx.snap           = vtk_graph_detail::captureVisualGraphSnapshot(vg);

		vtk_graph_detail::buildScene(ctx);

		ctx.renderWindow = vtkSmartPointer<vtkRenderWindow>::New();
		ctx.renderWindow->AddRenderer(ctx.renderer);
		ctx.renderWindow->SetSize(opts.width, opts.height);
		ctx.renderWindow->SetWindowName(opts.windowTitle.c_str());

		if (!pngPath.empty()) {
			ctx.renderWindow->SetOffScreenRendering(1);
			vtk_graph_detail::saveScreenshot(ctx.renderWindow, pngPath);
			return std::filesystem::exists(pngPath) && std::filesystem::file_size(pngPath) > 0;
		}

		ctx.interactor = vtkSmartPointer<vtkRenderWindowInteractor>::New();
		vtkNew<vtkInteractorStyleTrackballCamera> style;
		ctx.interactor->SetInteractorStyle(style);
		ctx.interactor->SetRenderWindow(ctx.renderWindow);
		ctx.renderWindow->Render();
		ctx.interactor->Initialize();
		ctx.interactor->Start();
		return true;
	}
};

/**
 * @class VtkGraphRenderer
 * @brief Adaptador compatible con el mixin `Drawable` (`GraphRenderer`) para renderizar un `VisualGraph` en VTK.
 */
class VtkGraphRenderer : public GraphRenderer {
	std::string     m_pngPath;
	VtkGraphOptions m_opts;
	std::ostream&   m_os;

public:
	explicit VtkGraphRenderer(std::ostream& os = std::cout,
	                          std::string pngPath = "",
	                          VtkGraphOptions opts = {})
		: m_pngPath(std::move(pngPath)), m_opts(std::move(opts)), m_os(os) {}

	std::ostream& render(const VisualGraph& graph) override {
		const bool ok = VtkGraphViewer::renderVisualGraph(graph, m_pngPath, m_opts);
		if (!m_pngPath.empty()) {
			m_os << "[VTK] Renderizado " << (ok ? "exitoso" : "fallido")
			     << " en: " << m_pngPath << std::endl;
		}
		return m_os;
	}
};

#endif // __VTK_GRAPH_VIEWER_H__
