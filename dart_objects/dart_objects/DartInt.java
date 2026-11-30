package dart_objects;

public class DartInt extends DartNum {

    private final long value;

    DartInt(long value) {
        this.value = value;
    }


    @Override
    public DartInt toInt() {
        return this;
    }

    @Override
    public DartString dartToString() {
        return new DartString(Long.toString(value));
    }





    @Override
    double doubleValue() {
        return value;
    }

    long longValue() {
        return value;
    }
}
