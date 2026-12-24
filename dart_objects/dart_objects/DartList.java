package dart_objects;

import java.util.ArrayList;
import java.util.Objects;

public class DartList extends DartObject {
    private final ArrayList<DartObject> values = new ArrayList<>();
    private final Class<? extends DartObject> elementClass;
    private final int elementListDepth;

    public DartList(Class<? extends DartObject> elementClass, int elementListDepth) {
        this.elementClass = elementClass;
        this.elementListDepth = elementListDepth;
    }

    public DartList(ArrayList<DartObject> list, Class<? extends DartObject> elementClass, int elementListDepth) {
        this.elementClass = elementClass;
        this.elementListDepth = elementListDepth;

        for (DartObject value : list)
            add(value);
    }


    public boolean isListOf(Class<? extends DartObject> targetClass, int targetDepth) {
        if (elementListDepth < targetDepth)
            return elementClass == null;

        if (targetClass == null)
            return elementListDepth == targetDepth && elementClass == null;

        if (elementListDepth == targetDepth)
            return elementClass == null || targetClass.isAssignableFrom(elementClass);

        return targetClass.isAssignableFrom(DartList.class);
    }




    // геттеры

    public DartInt length() {
        return new DartInt((long) values.size());
    }

    public void setLength(DartInt value) {
        long newLength = value.longValue();
        int size = (int) newLength;

        if (newLength < 0 || newLength > Integer.MAX_VALUE)
            throw new IllegalArgumentException("RangeError (length): Invalid value: Not in inclusive range 0..576460752303423487: " + newLength);

        if (size < values.size()) {
            while (values.size() != size) {
                values.removeLast();
            }
        }
        else if (size > values.size()) {
            while (values.size() != size) {
                values.add(null);
            }
        }
    }

    public DartObject first() {
        if (values.size() < 1)
            throw new IllegalArgumentException("Bad state: No element");

        return values.get(0);
    }

    public void setFirst(DartObject value) {
        if (values.size() < 1)
            throw new IllegalArgumentException("Bad state: No element");

        checkElement(value);
        values.set(0, value);
    }

    public DartBool isEmpty() {
        return new DartBool(values.isEmpty());
    }

    public DartBool isNotEmpty() {
        return new DartBool(!values.isEmpty());
    }


    public DartObject last() {
        if (values.size() < 1)
            throw new IllegalArgumentException("Bad state: No element");

        return values.get(values.size() - 1);
    }

    public void setLast(DartObject value) {
        if (values.size() < 1)
            throw new IllegalArgumentException("Bad state: No element");

        checkElement(value);
        values.set(values.size() - 1, value);
    }



    public void add(DartObject value) {
        checkElement(value);
        values.add(value);
    }

    public void clear() {
        values.clear();
    }

    public DartObject removeAt(DartInt index) {
        checkIndex(index);
        return values.remove(checkIndex(index));
    }

    public DartObject removeLast() {
        return values.removeLast();
    }


    //операторы
    // +
    public DartList addNewList(DartList other) {
        if (!other.isListOf(elementClass, elementListDepth))
            throw new IllegalArgumentException("type '" + getTypeName(other) + "' is not a subtype of type '" + getTypeName(elementClass, elementListDepth + 1) + "' of 'other'");


        DartList list = new DartList(elementClass, elementListDepth);
        list.values.addAll(values);
        list.values.addAll(other.values);
        return list;
    }

    @Override
    public DartBool equal(DartObject other) {
        return new DartBool(this == other);
    }

    // []
    public DartObject get(DartInt index) {
        return values.get(checkIndex(index));
    }

    // []=
    public void set(DartInt index, DartObject value) {
        checkElement(value);
        values.set(checkIndex(index), value);
    }



    @Override
    public DartString dartToString() {
        return new DartString(values.toString());
    }

    @Override
    public DartInt dartHashCode() {
        return new DartInt(Objects.hash(values));
    }



    // вспомогательные методы

    private int checkIndex(DartInt index) {
        long value = index.longValue();

        if (value < 0 || value >= values.size()) {
            if (values.size() == 0)
                throw new IllegalArgumentException("RangeError (length): Invalid value: Valid value range is empty: " + value);
            if (values.size() == 1)
                throw new IllegalArgumentException("RangeError (length): Invalid value: Only valid value is 0: " + value);

            throw new IllegalArgumentException("RangeError (length): Invalid value: Not in inclusive range 0.." + (values.size() - 1) + ": " + value);
        }

        return (int) value;
    }

    private void checkElement(DartObject value) {
        if (value == null)
            return;

        boolean isValid = true;

        if (elementListDepth == 0)
            isValid = elementClass != null && elementClass.isInstance(value);
        else
            isValid = value instanceof DartList && ((DartList)value).isListOf(elementClass, elementListDepth - 1);

        if (!isValid)
            throw new IllegalArgumentException("type '" + getTypeName(value) + "' is not a subtype of type '" + getTypeName(elementClass, elementListDepth) + "' of 'value'");
    }

    private String getTypeName(Class<? extends DartObject> type, int depth) {
        String name;

        if (type == null)
            name = "Null";
        else if (type == DartObject.class)
            name = "Object";
        else if (type == DartNum.class)
            name = "num";
        else if (type == DartInt.class)
            name = "int";
        else if (type == DartDouble.class)
            name = "double";
        else if (type == DartBool.class)
            name = "bool";
        else if (type == DartString.class)
            name = "String";
        else
            name = type.getSimpleName();

        for (int i = 0; i < depth; i++)
            name = "List<" + name + ">";

        return name;
    }

    private String getTypeName(DartObject value) {
        if (value == null)
            return "Null";

        if (value instanceof DartList) {
            DartList list = (DartList)value;

            return getTypeName(list.elementClass, list.elementListDepth + 1);
        }

        return getTypeName(value.getClass(), 0);
    }


    private static boolean matchesListType(DartObject value, Class<? extends DartObject> elementClass, int depth) {
        return value instanceof DartList && ((DartList)value).isListOf(elementClass, depth);
    }

    public static DartBool isTypedList(DartObject value, Class<? extends DartObject> elementClass, int depth) {
        return new DartBool(matchesListType(value, elementClass, depth));
    }

    public static DartBool isNotTypedList(DartObject value, Class<? extends DartObject> elementClass, int depth) {
        return new DartBool(!matchesListType(value, elementClass, depth));
    }

    public static DartList castToTypedList(DartObject value, Class<? extends DartObject> elementClass, int depth) {
        if (value == null)
            return null;

        if (!matchesListType(value, elementClass, depth))
            throw new ClassCastException();

        return (DartList) value;
    }
}
