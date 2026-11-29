//
// Created by ingsto on 14.11.26.
//
// Sprite: Textur, Deckungsform und Darstellung eines 2D-Bildes.
// Die Kollisionsform entsteht aus dem Alphakanal und liegt lokal (unrotiert);
// gezeichnet wird ueber Render2d (DrawSprite/DrawTexture).
//
#include <sgl/Sprite.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

#include <sgl/Context.hpp>
#include <sgl/GL.hpp>
#include <sgl/Log.hpp>

namespace sgl {

using namespace gl;

namespace {
  bool HasCurrentContext() {
    return GetCurrentWindow() != nullptr && gl::glCreateTextures != nullptr;
  }
}  // namespace

Sprite::~Sprite() { unload(); }

Sprite::Sprite(Sprite &&other) noexcept { moveFrom(other); }

Sprite &Sprite::operator=(Sprite &&other) noexcept {
  if (this == &other) return *this;

  unload();
  moveFrom(other);

  return *this;
}

void Sprite::moveFrom(Sprite &other) {
  m_texture      = std::move(other.m_texture);
  m_pixels       = std::move(other.m_pixels);
  m_shape        = std::move(other.m_shape);
  m_sourceX      = other.m_sourceX;
  m_sourceY      = other.m_sourceY;
  m_sourceWidth  = other.m_sourceWidth;
  m_sourceHeight = other.m_sourceHeight;
  m_origin       = other.m_origin;
  m_tint         = other.m_tint;
  m_flipX        = other.m_flipX;
  m_flipY        = other.m_flipY;
  m_smooth       = other.m_smooth;
  m_threshold    = other.m_threshold;

  other.m_sourceX      = 0;
  other.m_sourceY      = 0;
  other.m_sourceWidth  = 0;
  other.m_sourceHeight = 0;
  other.m_shape        = CollisionShape{};
  other.m_pixels       = Image{};
}

void Sprite::unload() {
  m_texture = Texture2d{};
  m_pixels  = Image{};
  m_shape   = CollisionShape{};

  m_sourceX      = 0;
  m_sourceY      = 0;
  m_sourceWidth  = 0;
  m_sourceHeight = 0;
}

// -----------------------------------------------------------------------------
// Laden
// -----------------------------------------------------------------------------
bool Sprite::loadFromImage(const Image &image, const bool smooth, const u8 collisionThreshold) {
  if (image.isEmpty()) {
    SLOGE << "Sprite: Bild ist ungueltig";
    return false;
  }

  unload();

  m_pixels    = image; // tiefe Kopie fuer die Deckungsform
  m_threshold = collisionThreshold;
  m_smooth    = smooth;

  m_sourceX      = 0;
  m_sourceY      = 0;
  m_sourceWidth  = image.getWidth();
  m_sourceHeight = image.getHeight();

  if (HasCurrentContext()) {
    try {
      TextureOptions options;
      options.mipmaps   = MipmapMode::None;
      options.isSrgb    = false;
      options.wrapS     = TextureWrap::ClampToEdge;
      options.wrapT     = TextureWrap::ClampToEdge;
      options.minFilter = smooth ? TextureFilter::Linear : TextureFilter::Nearest;
      options.magFilter = options.minFilter;
      m_texture = Texture2d::FromImage(image, options);
    } catch (const std::exception &error) {
      SLOGW << "Sprite: Textur laesst sich nicht anlegen (" << error.what() << ", Kollision funktioniert trotzdem)";
    }
  }

  rebuildShape();

  return true;
}

bool Sprite::loadFromTexture(const Texture2d &texture, const bool smooth, const u8 collisionThreshold) {
  if (!texture.isValid()) {
    SLOGE << "Sprite: Textur ist ungueltig";
    return false;
  }

  if (!HasCurrentContext()) {
    SLOGE << "Sprite: Textur ohne OpenGL-Kontext nicht lesbar";
    return false;
  }

  unload();

  m_threshold = collisionThreshold;
  m_smooth    = smooth;

  // Pixel fuer die Deckungsform aus der GPU zurueckholen und eine eigene Textur
  // anlegen (Texture2d ist move-only, die uebergebene bleibt beim Aufrufer)
  try {
    m_pixels = texture.readBack();
  } catch (const std::exception &error) {
    SLOGW << "Sprite: Pixel der Textur lassen sich nicht lesen (" << error.what() << ")";
    m_pixels = Image{};
  }

  if (!m_pixels.isEmpty()) {
    SLOGW << "Sprite: Pixel der Textur lassen sich nicht lesen (Kollision entfaellt)";
  }

  if (!m_pixels.isEmpty()) {
    try {
      TextureOptions options;
      options.mipmaps   = MipmapMode::None;
      options.isSrgb    = false;
      options.wrapS     = TextureWrap::ClampToEdge;
      options.wrapT     = TextureWrap::ClampToEdge;
      options.minFilter = smooth ? TextureFilter::Linear : TextureFilter::Nearest;
      options.magFilter = options.minFilter;
      m_texture = Texture2d::FromImage(m_pixels, options);
    } catch (const std::exception &error) {
      SLOGW << "Sprite: Textur laesst sich nicht anlegen (" << error.what() << ")";
    }
  }

  m_sourceX      = 0;
  m_sourceY      = 0;
  m_sourceWidth  = texture.getWidth();
  m_sourceHeight = texture.getHeight();

  rebuildShape();

  return m_texture.isValid();
}

bool Sprite::loadFromTexture(Texture2d &&texture, const i32 width, const i32 height) {
  if (!texture.isValid()) {
    SLOGE << "Sprite: Textur ist ungueltig";

    return false;
  }

  unload();

  m_texture      = std::move(texture);
  m_sourceX      = 0;
  m_sourceY      = 0;
  m_sourceWidth  = (width > 0) ? width : m_texture.getWidth();
  m_sourceHeight = (height > 0) ? height : m_texture.getHeight();

  // keine Pixel, keine Deckungsform: der Aufrufer liefert die Form selbst
  return true;
}

bool Sprite::setSourceRect(const i32 x, const i32 y, const i32 width, const i32 height, const bool rebuild) {
  const i32 textureWidth  = !m_pixels.isEmpty() ? m_pixels.getWidth() : m_texture.getWidth();
  const i32 textureHeight = !m_pixels.isEmpty() ? m_pixels.getHeight() : m_texture.getHeight();

  // ohne Textur und ohne Pixel (kein GL-Kontext) ist keine Referenzgroesse
  // bekannt -- dann entscheidet der Aufrufer ueber die Gueltigkeit
  const bool checkBounds = (textureWidth > 0) && (textureHeight > 0);

  if ((width <= 0) || (height <= 0) || (x < 0) || (y < 0) ||
      (checkBounds && (((x + width) > textureWidth) || ((y + height) > textureHeight)))) {
    SLOGW << "Sprite: Ausschnitt " << width << "x" << height << " bei " << x << "," << y << " passt nicht in "
          << textureWidth << "x" << textureHeight;
    return false;
  }

  m_sourceX      = x;
  m_sourceY      = y;
  m_sourceWidth  = width;
  m_sourceHeight = height;

  if (rebuild) rebuildShape();

  return true;
}

void Sprite::resetSourceRect() {
  m_sourceX      = 0;
  m_sourceY      = 0;
  m_sourceWidth  = !m_pixels.isEmpty() ? m_pixels.getWidth() : m_texture.getWidth();
  m_sourceHeight = !m_pixels.isEmpty() ? m_pixels.getHeight() : m_texture.getHeight();

  rebuildShape();
}

i32 Sprite::getSourceX() const { return m_sourceX; }

i32 Sprite::getSourceY() const { return m_sourceY; }

Rectangle Sprite::getSourceRect() const {
  return Rectangle{static_cast<f32>(m_sourceX), static_cast<f32>(m_sourceY), static_cast<f32>(m_sourceWidth),
                   static_cast<f32>(m_sourceHeight)};
}

// -----------------------------------------------------------------------------
// Deckungsform
// -----------------------------------------------------------------------------
void Sprite::rebuildShape() {
  m_shape = CollisionShape{};

  if (m_pixels.isEmpty() || (m_sourceWidth <= 0) || (m_sourceHeight <= 0)) return;

  const Image &image = m_pixels;

  // Ausschnitt als eigenes Bild herausschneiden (nur wenn noetig)
  if ((m_sourceX == 0) && (m_sourceY == 0) && (m_sourceWidth == image.getWidth()) && (m_sourceHeight == image.getHeight())) {
    m_shape = CollisionShape::FromImage(image, m_threshold);
  } else {
    const Image cropped = image.cropped(m_sourceX, m_sourceY, m_sourceWidth, m_sourceHeight);

    m_shape = CollisionShape::FromImage(cropped, m_threshold);
  }

  // Bezugspunkt der Form = origin des Sprites (Zeichnen und Kollision gleich)
  m_shape.setPivot(vec2(m_origin.x * static_cast<f32>(m_sourceWidth), m_origin.y * static_cast<f32>(m_sourceHeight)));
}

// -----------------------------------------------------------------------------
// Darstellung
// -----------------------------------------------------------------------------
void Sprite::setOrigin(const vec2 &normalized) {
  m_origin = vec2(std::clamp(normalized.x, 0.0f, 1.0f), std::clamp(normalized.y, 0.0f, 1.0f));

  if (m_shape.isValid()) {
    m_shape.setPivot(
        vec2(m_origin.x * static_cast<f32>(m_sourceWidth), m_origin.y * static_cast<f32>(m_sourceHeight)));
  }
}

vec2 Sprite::getOrigin() const { return m_origin; }

void Sprite::setTint(const Color &tint) { m_tint = tint; }

const Color &Sprite::getTint() const { return m_tint; }

void Sprite::setFlip(const bool flipX, const bool flipY) {
  m_flipX = flipX;
  m_flipY = flipY;
}

void Sprite::setFlippedX(const bool flipX) { m_flipX = flipX; }

void Sprite::setFlippedY(const bool flipY) { m_flipY = flipY; }

bool Sprite::isFlippedX() const { return m_flipX; }

bool Sprite::isFlippedY() const { return m_flipY; }

bool Sprite::isSmooth() const { return m_smooth; }

void Sprite::setSmooth(const bool smooth) {
  m_smooth = smooth;

  if (m_texture.isValid()) {
    m_texture.setFilter(smooth ? TextureFilter::Linear : TextureFilter::Nearest,
                        smooth ? TextureFilter::Linear : TextureFilter::Nearest, MipmapMode::None);
  }
}

// -----------------------------------------------------------------------------
// Abfragen
// -----------------------------------------------------------------------------
bool Sprite::isValid() const { return m_texture.isValid() && (m_sourceWidth > 0) && (m_sourceHeight > 0); }

bool Sprite::hasShape() const { return m_shape.isValid(); }

i32 Sprite::getWidth() const { return m_sourceWidth; }

i32 Sprite::getHeight() const { return m_sourceHeight; }

vec2 Sprite::getSize() const { return vec2(static_cast<f32>(m_sourceWidth), static_cast<f32>(m_sourceHeight)); }

const Texture2d &Sprite::getTexture() const { return m_texture; }

const CollisionShape &Sprite::getShape() const { return m_shape; }

const Image &Sprite::getPixels() const { return m_pixels; }

// -----------------------------------------------------------------------------
// Kollision
// -----------------------------------------------------------------------------
bool Sprite::containsPoint(const vec2 &worldPoint, const vec2 &position, const f32 rotationDegrees) const {
  return m_shape.containsWorldPoint(worldPoint, position, rotationDegrees);
}

bool Sprite::collidesWith(const Sprite &other, const vec2 &position, const f32 rotationDegrees,
                          const vec2 &otherPosition, const f32 otherRotationDegrees) const {
  return m_shape.overlaps(other.m_shape, position, rotationDegrees, otherPosition, otherRotationDegrees);
}

// -----------------------------------------------------------------------------
// Freie Funktionen
// -----------------------------------------------------------------------------
Sprite LoadSpriteFromTexture(const Texture2d &texture) {
  Sprite sprite;
  if (!sprite.loadFromTexture(texture)) return Sprite{};

  return sprite;
}

Sprite LoadSpriteFromImage(const Image &image) {
  Sprite sprite;
  if (!sprite.loadFromImage(image)) return Sprite{};

  return sprite;
}

}  // namespace sgl

