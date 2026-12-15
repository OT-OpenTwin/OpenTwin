#include "FixturePythonWrapper.h"
#include "PythonObjectWrapper/CPythonObjectBorrowed.h"
#include "PythonObjectWrapper/CPythonObjectNew.h"

#include <type_traits>
#include <utility>

namespace
{
	class FixtureCPythonObject : public testing::Test
	{
	protected:
		void SetUp() override
		{
			getTestPythonWrapper();
		}
	};
	static_assert(!std::is_constructible_v<CPythonObject, PyObject*>);
	static_assert(!std::is_copy_constructible_v<CPythonObjectNew>);
	static_assert(!std::is_copy_constructible_v<CPythonObjectBorrowed>);
}

TEST_F(FixtureCPythonObject, NewReferenceIsAdoptedAndReleased)
{
	CPythonObjectNew owner(PyList_New(0));
	ASSERT_TRUE(owner.ReferenceIsSet());
	EXPECT_EQ(owner.getRefCount(), 1);
	CPythonObjectBorrowed observer(owner);
	owner.FreePythonObject();
	EXPECT_FALSE(owner.ReferenceIsSet());
	EXPECT_EQ(observer.getRefCount(), 1);
	owner.FreePythonObject();
	EXPECT_EQ(observer.getRefCount(), 1);
}

TEST_F(FixtureCPythonObject, BorrowedResetRetainsTheSameObjectBeforeRelease)
{
	CPythonObjectNew owner(PyList_New(0));
	ASSERT_TRUE(owner.ReferenceIsSet());
	{
		CPythonObjectBorrowed borrowed(owner);
		EXPECT_EQ(owner.getRefCount(), 2);
		owner.FreePythonObject();
		PyObject* object = borrowed;
		borrowed.reset(object);
		EXPECT_EQ(static_cast<PyObject*>(borrowed), object);
		EXPECT_EQ(borrowed.getRefCount(), 1);
		owner.reset(Py_NewRef(object));
	}
	EXPECT_EQ(owner.getRefCount(), 1);
}

TEST_F(FixtureCPythonObject, MoveAssignmentReleasesPreviousReference)
{
	CPythonObjectNew destination(PyList_New(0));
	CPythonObjectNew source(PyDict_New());
	ASSERT_TRUE(destination.ReferenceIsSet());
	ASSERT_TRUE(source.ReferenceIsSet());
	CPythonObjectBorrowed previous(destination);
	PyObject* incoming = source;
	destination = std::move(source);
	EXPECT_FALSE(source.ReferenceIsSet());
	EXPECT_EQ(static_cast<PyObject*>(destination), incoming);
	EXPECT_EQ(destination.getRefCount(), 1);
	EXPECT_EQ(previous.getRefCount(), 1);

	CPythonObjectNew moved(std::move(destination));
	EXPECT_FALSE(destination.ReferenceIsSet());
	EXPECT_EQ(static_cast<PyObject*>(moved), incoming);
	CPythonObject& alias = moved;
	moved.reset(std::move(alias));
	EXPECT_EQ(moved.getRefCount(), 1);
}

TEST_F(FixtureCPythonObject, ReleaseTransfersReferenceToTuple)
{
	CPythonObjectNew tuple(PyTuple_New(1));
	CPythonObjectNew item(PyList_New(0));
	ASSERT_TRUE(tuple.ReferenceIsSet());
	ASSERT_TRUE(item.ReferenceIsSet());
	PyObject* object = item;
	ASSERT_EQ(PyTuple_SetItem(tuple, 0, item.release()), 0);
	EXPECT_FALSE(item.ReferenceIsSet());
	EXPECT_EQ(PyTuple_GetItem(tuple, 0), object);
	EXPECT_EQ(Py_REFCNT(object), 1);
	EXPECT_EQ(item.release(), nullptr);
}

TEST_F(FixtureCPythonObject, ResetToNullReleasesAnOwnedReference)
{
	CPythonObjectNew owner(PyList_New(0));
	ASSERT_TRUE(owner.ReferenceIsSet());
	CPythonObjectBorrowed borrowed(owner);
	owner.reset(nullptr);
	EXPECT_EQ(owner.getRefCount(), 0);
	EXPECT_EQ(borrowed.getRefCount(), 1);
	borrowed.reset(nullptr);
	EXPECT_EQ(borrowed.getRefCount(), 0);
}
