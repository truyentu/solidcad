// libs/TubeCAD.Model/src/Features/BooleanFeature.cpp
#include <TubeCAD/Model/Features/BooleanFeature.h>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Common.hxx>

namespace TubeCAD::Model {

BooleanFeature::BooleanFeature(int id)
    : m_id(id)
    , m_name(QString("Boolean%1").arg(id))
{
}

BooleanFeature::~BooleanFeature() = default;

std::vector<int> BooleanFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_firstShape) {
        deps.push_back(m_firstShape->id());
    }
    if (m_secondShape) {
        deps.push_back(m_secondShape->id());
    }
    return deps;
}

bool BooleanFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();

    if (!m_firstShape) {
        m_errorMessage = "No first shape assigned";
        m_isDirty = false;
        return false;
    }

    if (!m_secondShape) {
        m_errorMessage = "No second shape assigned";
        m_isDirty = false;
        return false;
    }

    if (!m_firstShape->hasShape()) {
        m_errorMessage = "First shape has no geometry";
        m_isDirty = false;
        return false;
    }

    if (!m_secondShape->hasShape()) {
        m_errorMessage = "Second shape has no geometry";
        m_isDirty = false;
        return false;
    }

    try {
        switch (m_booleanType) {
        case BooleanType::Union: {
            BRepAlgoAPI_Fuse fuse(m_firstShape->shape(), m_secondShape->shape());
            fuse.Build();
            if (!fuse.IsDone()) {
                m_errorMessage = "Boolean union failed";
                m_isDirty = false;
                return false;
            }
            m_shape = fuse.Shape();
            break;
        }

        case BooleanType::Cut: {
            BRepAlgoAPI_Cut cut(m_firstShape->shape(), m_secondShape->shape());
            cut.Build();
            if (!cut.IsDone()) {
                m_errorMessage = "Boolean cut failed";
                m_isDirty = false;
                return false;
            }
            m_shape = cut.Shape();
            break;
        }

        case BooleanType::Intersection: {
            BRepAlgoAPI_Common common(m_firstShape->shape(), m_secondShape->shape());
            common.Build();
            if (!common.IsDone()) {
                m_errorMessage = "Boolean intersection failed";
                m_isDirty = false;
                return false;
            }
            m_shape = common.Shape();
            break;
        }
        }

    } catch (const Standard_Failure& e) {
        m_errorMessage = QString("OCCT error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

bool BooleanFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void BooleanFeature::setFirstShape(IFeature* feature)
{
    if (m_firstShape != feature) {
        m_firstShape = feature;
        m_isDirty = true;
    }
}

void BooleanFeature::setSecondShape(IFeature* feature)
{
    if (m_secondShape != feature) {
        m_secondShape = feature;
        m_isDirty = true;
    }
}

void BooleanFeature::setBooleanType(BooleanType type)
{
    if (m_booleanType != type) {
        m_booleanType = type;
        m_isDirty = true;
    }
}

} // namespace TubeCAD::Model
