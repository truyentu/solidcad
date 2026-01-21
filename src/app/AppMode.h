/**
 * @file AppMode.h
 * @brief Application mode enum for Hybrid CAD workflow
 */

#pragma once

/**
 * @enum HybridAppMode
 * @brief Application modes for Hybrid CAD workflow
 *
 * | Mode   | Trigger              | UI Changes                    |
 * |--------|----------------------|-------------------------------|
 * | Normal | Default, Escape      | 3D navigation, selection      |
 * | Sketch | Double-click Sketch  | 2D view, constraint toolbar   |
 * | Tube   | Click "New Tube"     | Click on STL mesh             |
 *
 * Note: This is separate from the RollCageDock::AppMode which handles
 * tube-specific modes (Select/DrawTube/EditTube).
 */
enum class HybridAppMode {
    Normal,     ///< Default 3D navigation and selection mode
    Sketch,     ///< 2D sketch editing mode with constraint toolbar
    Tube        ///< Tube drawing on STL mesh mode
};
