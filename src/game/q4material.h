// q4material.h - the images Quake 4's materials load.
//
// Reads material files (materials/*.mtr) and their templates (guides/*.guide)
// the way the game does: material stages, image programs, and guide and
// inlineGuide templates. Every image a stage loads becomes the text the game
// names it by, with the depth the game builds it at; mtr_dds_name gives the
// file the game looks for it precompressed (docs/quake4-notes.md,
// "Precompressed textures").
#pragma once
#include "rt/rt.h"

// id Tech 4's texture depths, lowest first. An image several stages load gets
// the highest; a high quality one is kept uncompressed.
enum { TD_SPECULAR, TD_DIFFUSE, TD_DEFAULT, TD_BUMP, TD_HIGH_QUALITY };

struct MtrImage {
    Str program;            // the game's name for it, lowercase: "addnormals( a_local, heightmap( a_h, 4))"
    int depth = -1;         // highest depth of the stages that load it normally; -1 if they all ask for high quality
    bool high = false;      // a stage asks for high quality (highquality, uncompressed, forceHighQuality)
    bool plain = true;      // an image file, not a program
    bool input = false;     // a plain image that is also an input of an image program
};

struct MtrGuide {
    Vec<Str> params;
    Str body;
};

struct MtrScan {
    Vec<MtrImage> images;
    int materials = 0;      // material bodies read
    int expanded = 0;       // guide and inlineGuide uses expanded
    int unparsed = 0;       // image programs that didn't parse
    int missing = 0;        // uses of templates that weren't found
    int work = 0;           // bytes read and made for templates

    void add_guides(const char* text, int len);      // every guide file first
    void add_materials(const char* text, int len);
    void finish();                                   // after the last material file

    // the parse
    Vec<MtrGuide> guides;
    StrMap guideIdx;        // lowercase name -> guides
    StrMap imageIdx;        // program -> images
    StrMap inputs;          // images used inside programs
};

// "progimg/addnormals/a_local_heightmap__a_h_4.dds" for the program above;
// "a/b.dds" for a plain image "a/b".
Str mtr_dds_name(const char* program);
// The first image a program names ("a_local" above).
Str mtr_subject(const char* program);
