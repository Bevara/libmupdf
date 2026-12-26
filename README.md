# libmupdf
This filter draws a page, the first by default, of XPS documents and electronic books (EPUB, FictionBook, Mobipocket) using MuPDF.

The picture is the page on white, at 144 dpi. Electronic books have no pages of their own: they are laid out on A5 pages, with a text of 11 points.

What is not drawn, or not as elsewhere:
- protected documents (Mobipocket and EPUB with DRM) are refused, and so are the Mobipocket books compressed with the HUFF/CDIC method, and Kindle's later formats (AZW3, KFX);
- comic books are left to [comiczip](https://github.com/Bevara/comiczip), [libarchive](https://github.com/Bevara/libarchive) and [comic7z](https://github.com/Bevara/comic7z), a thousand times smaller for a ZIP archive;
- PDF, SVG and office documents are left out of this build of MuPDF;
- the module holds fonts for about thirty scripts in use today; it has no bold or italic for most of them, and none for historic scripts;
- in XPS, radial gradients whose origin lies on the edge of their ellipse or beyond differ from Windows, and JPEG XR pictures of more than four colours are left blank.

The module is large (13 MB), of which 8 MB are its fonts.

It is licensed as a whole under the GNU Affero General Public License, version 3 or later, as MuPDF is: see [LICENCE](LICENCE).

## Contents, and choosing one

The contents of a document are its pages. How many there are is told for XPS, and the size and the label of the one shown only, since each page would have to be opened. Counting those of an electronic book means laying it out whole: the filter tells the page it shows, and the others can be chosen all the same.

The filter tells it to the page in the member `contents` of the JSON text it sets as `Metadata` (`meta_json.h`): `contents()` of the universal tags returns it as a list, and `item="3"` or `select(3)` chooses. Items are counted from 1. The argument of the filter is `item`; without it, or with 0, the output is what it always was. One that the file does not have gives no picture, and `"item": 0` in the text. It takes the full solver 1.0.14 and the universal tags 1.0.13, or later ones.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute libmupdf_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
