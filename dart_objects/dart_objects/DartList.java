package dart_objects;

import java.util.ArrayList;
import java.util.Objects;

public class DartList extends DartObject {
    private final ArrayList<DartObject> values = new ArrayList<>();

    public DartList() {}

    public DartList(ArrayList<DartObject> list) {
        values.addAll(list);
    }

    public void set(ArrayList<DartObject> other) {
        values.clear();
        values.addAll(other);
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

        values.set(values.size() - 1, value);
    }



    public void add(DartObject value) {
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
    // +=
    public void addList(DartList other) {
        values.addAll(other.values);
    }

    // +
    public DartList addNewList(DartList other) {
        DartList list = new DartList();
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
        checkIndex(index);
        return values.get(checkIndex(index));
    }

    // []=
    public void set(DartInt index, DartObject value) {
        checkIndex(index);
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



}
