import { retroGenres } from "./retro-games.js";

const percent = (value) => `${Math.round(value * 100)}%`;
const pixels = (value) => `${Math.round(value)} px`;
const genreNames = ["Space shooter", "Platformer", "Racing", "Dungeon crawler", "Pong", "Survivors-like",
  "City builder", "Artillery", "Rotate through all"];
const paletteNames = ["Handheld green", "Amber terminal", "Ice", "Paper white"];

// Names are stored alongside the other material profiles and custom presets.
export const retroRanges = {
  retroScreen: [
    ["retroGenre", "retroGenre", "Game", 0, retroGenres.length, 1, retroGenres.length, (value) => genreNames[Math.round(value)]],
    ["retroDepth", "retroDepth", "Color depth", 1, 2, 1, 2, (value) => value < 1.5 ? "1-bit monochrome" : "2-bit four tones"],
    ["retroPalette", "retroPalette", "Palette", 0, 3, 1, 0, (value) => paletteNames[Math.round(value)]],
    ["retroPixel", "retroPixel", "Pixel size", 2, 8, .5, 3, pixels],
    ["retroSpeed", "retroSpeed", "Simulation speed", .25, 3, .05, 1, (value) => `${value.toFixed(2)}×`],
    ["retroDensity", "retroDensity", "Entity density", 0, 1, .01, .5, percent],
  ],
  retroCrt: [
    ["retroScanlines", "retroScanlines", "Scanlines", 0, 1, .01, .35, percent],
    ["retroPersistence", "retroPersistence", "Phosphor persistence", 0, 1, .01, .4, percent],
    ["retroCurvature", "retroCurvature", "Screen curvature", 0, 1, .01, 0, percent],
    ["retroTransparency", "retroTransparency", "Transparency", 0, 1, .01, .35, percent],
    ["retroRefraction", "retroRefraction", "Refraction", 0, 1, .01, 0, percent],
  ],
};

export const retroChecks = { retroAnimated: true };

export const retroPresets = [
  ["Pocket Arcade", { mineralProfile: "retro" }],
  ["Amber Mainframe", { mineralProfile: "retro", retroPalette: 1, retroDepth: 1, retroScanlines: .7, retroPersistence: .8,
    retroCurvature: .45, retroPixel: 4 }],
  ["Frantic Cabinet", { mineralProfile: "retro", retroPalette: 2, retroSpeed: 2.4, retroDensity: 1, retroPixel: 2.5,
    retroScanlines: .2, retroPersistence: .65 }],
  ["Mosaic Lens", { mineralProfile: "retro", retroPalette: 3, retroTransparency: .8, retroRefraction: 1, retroPixel: 6,
    retroScanlines: 0, retroPersistence: .2 }],
];
