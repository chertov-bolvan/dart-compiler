package dart_objects;

import java.util.ArrayList;

public class DartList extends DartObject {
    private final ArrayList<DartObject> values = new ArrayList<>();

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

    public DartObject get(DartInt index) {
        return values.get(checkIndex(index));
    }

    public void set(DartInt index, DartObject value) {
        values.set(checkIndex(index), value);
    }

    public void add(DartObject value) {
        values.add(value);
    }


    @Override
    public DartString dartToString() {
        return new DartString(values.toString());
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
