package dart_objects;

public class DartInt extends DartNum {

    private long value;

    public DartInt(long value) {
        this.value = value;
    }

    @Override
    public void set(DartNum value) {
        if (value instanceof DartDouble) {
            throw new IllegalArgumentException("A value of type 'double' can't be assigned to a variable of type 'int'.\n" +
                    "Try changing the type of the variable, or casting the right-hand type to 'int'.");
        }

        this.value = ((DartInt) value).value;
    }

    public void set(long value) {
        this.value = value;
    }

    public void set(double value) {
        throw new IllegalArgumentException("A value of type 'double' can't be assigned to a variable of type 'int'.\n" +
                "Try changing the type of the variable, or casting the right-hand type to 'int'.");
    }


    @Override
    public DartInt toInt() {
        return this;
    }

    @Override
    public DartString dartToString() {
        return new DartString(Long.toString(value));
    }

    // геттеры

    public DartBool isEven() {
        return new DartBool(value % 2 == 0 );
    }

    public DartBool isOdd() {
        return new DartBool(value % 2 != 0 );
    }



    @Override
    double doubleValue() {
        return value;
    }

    long longValue() {
        return value;
    }
}
